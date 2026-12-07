// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
#include "UserShaders.hpp"

#include "ExportController.hpp"

#include "camawesome/core/Filters.hpp"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSaveFile>
#include <QVariantMap>

namespace camawesome::app {

namespace {

struct BuiltIn {
    const char* name;
    const char* code;
};

// Small examples to start from: each shows one thing a shader can do.
const BuiltIn kBuiltIns[] = {
    {"Ripple from the centre", core::kDefaultUserShader},
    {"Heightmap glare (choose a Picture)", core::kHeightmapShader},
    {"Thermal camera", R"(// name: Thermal camera
// Brightness as heat: Setting 1 is contrast, Setting 2 mixes the original back in.
vec3 heat(float t)
{
    t = clamp(t, 0.0, 1.0);
    return clamp(vec3(1.5 * t - 0.2, sin(t * 3.14159) * 1.1 - 0.1, 1.0 - 2.0 * t + 0.2 * step(0.85, t) * 5.0 * (t - 0.85) * 4.0), 0.0, 1.0);
}
void mainImage(out vec4 fragColor, in vec2 fragCoord)
{
    vec2 uv = fragCoord / iResolution.xy;
    vec4 c = texture(iChannel0, uv);
    float l = dot(c.rgb, vec3(0.299, 0.587, 0.114));
    l = (l - 0.5) * mix(0.5, 2.5, iParams.x) + 0.5;
    fragColor = vec4(mix(heat(l), c.rgb, iParams.y * 0.8), c.a);
}
)"},
    {"Kaleidoscope", R"(// name: Kaleidoscope
// Setting 1 is the number of mirrors, Setting 2 how fast it turns.
void mainImage(out vec4 fragColor, in vec2 fragCoord)
{
    vec2 uv = fragCoord / iResolution.xy - 0.5;
    uv.x *= iResolution.x / iResolution.y;
    float n = floor(mix(3.0, 12.0, iParams.x));
    float a = atan(uv.y, uv.x) + iTime * (iParams.y - 0.5);
    float r = length(uv);
    float s = 6.2831853 / n;
    a = abs(mod(a, s) - s * 0.5);
    vec2 p = vec2(cos(a), sin(a)) * r;
    p.x /= iResolution.x / iResolution.y;
    fragColor = texture(iChannel0, p + 0.5);
}
)"},
    {"Drifting sparkles (particles)", R"(// name: Drifting sparkles (particles)
// Particles in a shader: each cell of a grid holds one spark, placed and timed from its cell number, so
// scrubbing and the export agree. Setting 1 is how many, Setting 2 their size, Setting 3 their speed; Colour tints them.
float hash(vec2 p) { p = fract(p * vec2(0.1031, 0.1030)); p += dot(p, p.yx + 33.33); return fract((p.x + p.y) * p.x); }
void mainImage(out vec4 fragColor, in vec2 fragCoord)
{
    vec2 uv = fragCoord / iResolution.xy;
    vec3 col = texture(iChannel0, uv).rgb;
    float cells = mix(6.0, 40.0, iParams.x);
    vec2 p = fragCoord / iResolution.y * cells;
    p.y -= iTime * mix(0.2, 3.0, iParams.z);
    vec2 id = floor(p);
    vec2 f = fract(p) - 0.5;
    vec2 at = vec2(hash(id), hash(id + 7.3)) - 0.5;
    float twinkle = 0.5 + 0.5 * sin(iTime * 4.0 + hash(id + 3.1) * 40.0);
    float d = length(f - at * 0.7);
    float spark = smoothstep(mix(0.02, 0.15, iParams.y), 0.0, d) * twinkle * step(0.4, hash(id + 1.7));
    fragColor = vec4(col + iColor.rgb * spark * 1.5, 1.0);
}
)"},
    {"Scanline glow", R"(// name: Scanline glow
// Bright lines with a soft bloom: Setting 1 is line darkness, Setting 2 the glow, Colour tints it.
void mainImage(out vec4 fragColor, in vec2 fragCoord)
{
    vec2 uv = fragCoord / iResolution.xy;
    vec3 c = texture(iChannel0, uv).rgb;
    vec3 glow = vec3(0.0);
    for (int i = -4; i <= 4; ++i)
        glow += texture(iChannel0, uv + vec2(float(i) * 3.0 / iResolution.x, 0.0)).rgb;
    glow /= 9.0;
    float line = 1.0 - iParams.x * 0.6 * step(0.5, fract(fragCoord.y * 0.5));
    fragColor = vec4((c + glow * glow * iParams.y * 1.5 * iColor.rgb) * line, 1.0);
}
)"},
};

QString nameOf(const QString& code, const QString& fallback)
{
    static const QRegularExpression re(QStringLiteral("^\\s*//\\s*name:\\s*(.+?)\\s*$"), QRegularExpression::MultilineOption);
    const auto m = re.match(code.left(400));
    return m.hasMatch() ? m.captured(1) : fallback;
}

QString readSmall(const QString& path)
{
    QFile f(path);
    if (f.size() > static_cast<qint64>(core::kMaxFilterText) || !f.open(QIODevice::ReadOnly)) return {};
    return QString::fromUtf8(f.readAll());
}

void addFolder(QVariantList& out, const QString& dir, const QString& source)
{
    const QDir d(dir);
    for (const QFileInfo& fi : d.entryInfoList({QStringLiteral("*.glsl")}, QDir::Files, QDir::Name)) {
        const QString code = readSmall(fi.filePath());
        if (code.isEmpty()) continue;
        out.push_back(QVariantMap{{QStringLiteral("name"), nameOf(code, fi.completeBaseName())},
                                  {QStringLiteral("code"), code},
                                  {QStringLiteral("source"), source},
                                  {QStringLiteral("path"), fi.filePath()}});
    }
}

// Extensions: plugins/<name>/*.glsl, next to the app and in the user's plugins folder.
void addExtensions(QVariantList& out, const QString& pluginsDir)
{
    const QDir d(pluginsDir);
    for (const QFileInfo& sub : d.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name))
        addFolder(out, sub.filePath(), sub.fileName());
}

} // namespace

QString userShadersDir()
{
    return QFileInfo(ExportController::userPluginsDir()).dir().filePath(QStringLiteral("shaders"));
}

QVariantList shaderPresets()
{
    QVariantList out;
    for (const BuiltIn& b : kBuiltIns)
        out.push_back(QVariantMap{{QStringLiteral("name"), QString::fromUtf8(b.name)},
                                  {QStringLiteral("code"), QString::fromUtf8(b.code)},
                                  {QStringLiteral("source"), QStringLiteral("Built in")},
                                  {QStringLiteral("path"), QString()}});
    addFolder(out, userShadersDir(), QStringLiteral("Yours"));
    addExtensions(out, ExportController::pluginsDir());
    addExtensions(out, ExportController::userPluginsDir());
    return out;
}

QString saveShaderPreset(const QString& name, const QString& code)
{
    QString file = name.trimmed();
    file.replace(QRegularExpression(QStringLiteral("[^A-Za-z0-9 _.-]")), QStringLiteral("_"));
    if (file.isEmpty() || code.size() > static_cast<qsizetype>(core::kMaxFilterText)) return {};
    QDir().mkpath(userShadersDir());
    const QString path = QDir(userShadersDir()).filePath(file + QStringLiteral(".glsl"));
    // The name goes in the first line, so the preset keeps it if the file is renamed.
    static const QRegularExpression named(QStringLiteral("^\\s*//\\s*name:.*$"), QRegularExpression::MultilineOption);
    QString body = code;
    const auto m = named.match(body.left(400));
    if (m.hasMatch()) body.replace(m.capturedStart(), m.capturedLength(), QStringLiteral("// name: ") + name.trimmed());
    else body.prepend(QStringLiteral("// name: ") + name.trimmed() + QLatin1Char('\n'));
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly)) return {};
    f.write(body.toUtf8());
    return f.commit() ? path : QString();
}

bool removeShaderPreset(const QString& path)
{
    const QFileInfo fi(path);
    if (fi.suffix() != QStringLiteral("glsl") || QDir(fi.absolutePath()) != QDir(userShadersDir())) return false;
    return QFile::remove(fi.absoluteFilePath());
}

} // namespace camawesome::app
