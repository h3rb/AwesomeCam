// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
#include "canawesome/render/Models.hpp"

#include <QFile>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>
#include <limits>
#include <map>
#include <mutex>
#include <sstream>
#include <stdexcept>

namespace canawesome::render {

namespace {

std::string lower(std::string s)
{
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

void addTriangle(Mesh& m, std::uint32_t a, std::uint32_t b, std::uint32_t c)
{
    if (m.triangles.size() >= kMaxModelTriangles)
        throw std::runtime_error("the model has more than " + std::to_string(kMaxModelTriangles) + " triangles");
    m.triangles.push_back({a, b, c});
}

void readObj(Mesh& m, const QByteArray& bytes)
{
    std::istringstream in(bytes.toStdString());
    std::string line;
    while (std::getline(in, line)) {
        if (line.size() < 2) continue;
        if (line[0] == 'v' && (line[1] == ' ' || line[1] == '\t')) {
            std::istringstream ls(line.substr(2));
            std::array<float, 3> v{};
            if (!(ls >> v[0] >> v[1] >> v[2])) throw std::runtime_error("a vertex line without three numbers");
            m.vertices.push_back(v);
        } else if (line[0] == 'f' && (line[1] == ' ' || line[1] == '\t')) {
            std::istringstream ls(line.substr(2));
            std::vector<std::uint32_t> face;
            std::string token;
            while (ls >> token) {
                // v, v/vt, v//vn or v/vt/vn; negative counts back from the last vertex so far.
                const long long i = std::stoll(token.substr(0, token.find('/')));
                const long long n = static_cast<long long>(m.vertices.size());
                const long long index = i < 0 ? n + i : i - 1;
                if (index < 0 || index >= n) throw std::runtime_error("a face uses a vertex that is not there");
                face.push_back(static_cast<std::uint32_t>(index));
            }
            for (std::size_t k = 2; k < face.size(); ++k) addTriangle(m, face[0], face[k - 1], face[k]);
        }
    }
}

void readStl(Mesh& m, const QByteArray& bytes)
{
    const auto binarySize = [&]() -> long long {
        if (bytes.size() < 84) return -1;
        std::uint32_t count = 0;
        std::memcpy(&count, bytes.constData() + 80, 4);
        return 84 + 50LL * count;
    }();
    const auto vertex = [&](float x, float y, float z) {
        // STL is Z-up: turn it so +z points up the picture.
        m.vertices.push_back({x, z, -y});
        return static_cast<std::uint32_t>(m.vertices.size() - 1);
    };
    if (binarySize == bytes.size()) {
        std::uint32_t count = 0;
        std::memcpy(&count, bytes.constData() + 80, 4);
        for (std::uint32_t t = 0; t < count; ++t) {
            const char* p = bytes.constData() + 84 + 50LL * t + 12; // past the normal
            float f[9];
            std::memcpy(f, p, sizeof(f));
            const auto a = vertex(f[0], f[1], f[2]), b = vertex(f[3], f[4], f[5]), c = vertex(f[6], f[7], f[8]);
            addTriangle(m, a, b, c);
        }
        return;
    }
    std::istringstream in(bytes.toStdString());
    std::string word;
    std::vector<std::uint32_t> corner;
    while (in >> word) {
        if (lower(word) != "vertex") continue;
        float x = 0, y = 0, z = 0;
        if (!(in >> x >> y >> z)) throw std::runtime_error("a vertex without three numbers");
        corner.push_back(vertex(x, y, z));
        if (corner.size() == 3) {
            addTriangle(m, corner[0], corner[1], corner[2]);
            corner.clear();
        }
    }
}

} // namespace

Mesh loadMesh(const std::string& path)
{
    QFile f(QString::fromStdString(path));
    if (!f.open(QIODevice::ReadOnly)) throw std::runtime_error("cannot open " + path);
    if (f.size() > 512LL * 1024 * 1024) throw std::runtime_error("the model file is over 512 MB");
    const QByteArray bytes = f.readAll();
    Mesh m;
    const std::string name = lower(path);
    if (name.ends_with(".obj")) readObj(m, bytes);
    else if (name.ends_with(".stl")) readStl(m, bytes);
    else throw std::runtime_error("not a model this app reads (.obj or .stl): " + path);
    if (m.triangles.empty()) throw std::runtime_error("the model has no faces");

    std::array<float, 3> lo{std::numeric_limits<float>::max(), std::numeric_limits<float>::max(), std::numeric_limits<float>::max()};
    std::array<float, 3> hi{std::numeric_limits<float>::lowest(), std::numeric_limits<float>::lowest(), std::numeric_limits<float>::lowest()};
    for (const auto& v : m.vertices) {
        for (std::size_t k = 0; k < 3; ++k) {
            if (!std::isfinite(v[k])) throw std::runtime_error("the model has a vertex that is not a number");
            lo[k] = std::min(lo[k], v[k]);
            hi[k] = std::max(hi[k], v[k]);
        }
    }
    float r2 = 0;
    for (auto& v : m.vertices) {
        for (std::size_t k = 0; k < 3; ++k) v[k] -= (lo[k] + hi[k]) / 2;
        r2 = std::max(r2, v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    }
    m.radius = r2 > 0 ? std::sqrt(r2) : 1.0f;
    return m;
}

std::shared_ptr<const Mesh> cachedMesh(const std::string& path, std::string* error)
{
    struct Entry {
        std::shared_ptr<const Mesh> mesh;
        std::string error;
    };
    static std::mutex lock;
    static std::map<std::string, Entry> cache;
    {
        const std::lock_guard g(lock);
        if (const auto it = cache.find(path); it != cache.end()) {
            if (error != nullptr) *error = it->second.error;
            return it->second.mesh;
        }
    }
    Entry e;
    try {
        e.mesh = std::make_shared<const Mesh>(loadMesh(path));
    } catch (const std::exception& ex) {
        e.error = ex.what();
    }
    const std::lock_guard g(lock);
    if (cache.size() > 32) cache.clear(); // a long session that went through many models
    if (error != nullptr) *error = e.error;
    return cache.emplace(path, std::move(e)).first->second.mesh;
}

QImage drawMesh(const Mesh& mesh, int pixels, float turn, float tilt, QColor color)
{
    pixels = std::clamp(pixels, 8, 4096);
    // Drawn at twice the size and scaled down: smooth edges.
    const int n = pixels * 2;
    const auto side = static_cast<std::size_t>(n);
    std::vector<float> depth(side * side, std::numeric_limits<float>::max());
    std::vector<std::uint32_t> rgba(side * side, 0);

    const float yaw = turn * 3.14159265f / 180.0f, pitch = tilt * 3.14159265f / 180.0f;
    const float cy = std::cos(yaw), sy = std::sin(yaw), cp = std::cos(pitch), sp = std::sin(pitch);
    const float half = static_cast<float>(n) / 2.0f;
    const float scale = half * 0.98f / mesh.radius;
    const float eye = 4.0f * mesh.radius; // a little perspective: the camera stands 4 radii away
    struct P {
        float x, y, z;
    };
    std::vector<P> screen(mesh.vertices.size());
    std::vector<P> world(mesh.vertices.size());
    for (std::size_t i = 0; i < mesh.vertices.size(); ++i) {
        const auto& v = mesh.vertices[i];
        // Turn about y, then tilt about x (positive tilts the top toward the viewer).
        const float x1 = v[0] * cy + v[2] * sy, z1 = -v[0] * sy + v[2] * cy;
        const float y2 = v[1] * cp - z1 * sp, z2 = v[1] * sp + z1 * cp;
        world[i] = {x1, y2, z2};
        const float f = eye / (eye - z2 * 0.999f) * 0.8f; // z toward the viewer
        screen[i] = {half + x1 * scale * f, half - y2 * scale * f, -z2};
    }
    // Light from the upper left, in front.
    float lx = -0.45f, ly = 0.6f, lz = 0.66f;
    const float ll = std::sqrt(lx * lx + ly * ly + lz * lz);
    lx /= ll;
    ly /= ll;
    lz /= ll;
    const float r = static_cast<float>(color.redF()), g = static_cast<float>(color.greenF()), b = static_cast<float>(color.blueF());
    for (const auto& t : mesh.triangles) {
        const P& a = screen[t[0]];
        const P& bb = screen[t[1]];
        const P& c = screen[t[2]];
        const P& wa = world[t[0]];
        const P& wb = world[t[1]];
        const P& wc = world[t[2]];
        // Face normal; models wind both ways, so the side toward the viewer is lit.
        float nx = (wb.y - wa.y) * (wc.z - wa.z) - (wb.z - wa.z) * (wc.y - wa.y);
        float ny = (wb.z - wa.z) * (wc.x - wa.x) - (wb.x - wa.x) * (wc.z - wa.z);
        float nz = (wb.x - wa.x) * (wc.y - wa.y) - (wb.y - wa.y) * (wc.x - wa.x);
        const float nl = std::sqrt(nx * nx + ny * ny + nz * nz);
        if (nl <= 0) continue;
        nx /= nl;
        ny /= nl;
        nz /= nl;
        if (nz < 0) {
            nx = -nx;
            ny = -ny;
            nz = -nz;
        }
        const float light = 0.28f + 0.72f * std::max(0.0f, nx * lx + ny * ly + nz * lz);
        const auto channel = [&](float v) { return static_cast<std::uint32_t>(std::clamp(v * light, 0.0f, 1.0f) * 255.0f + 0.5f); };
        const std::uint32_t px = channel(r) | (channel(g) << 8) | (channel(b) << 16) | 0xff000000u;

        const float area = (bb.x - a.x) * (c.y - a.y) - (bb.y - a.y) * (c.x - a.x);
        if (std::abs(area) < 1e-6f) continue;
        const int x0 = std::max(0, static_cast<int>(std::floor(std::min({a.x, bb.x, c.x}))));
        const int x1 = std::min(n - 1, static_cast<int>(std::ceil(std::max({a.x, bb.x, c.x}))));
        const int y0 = std::max(0, static_cast<int>(std::floor(std::min({a.y, bb.y, c.y}))));
        const int y1 = std::min(n - 1, static_cast<int>(std::ceil(std::max({a.y, bb.y, c.y}))));
        for (int y = y0; y <= y1; ++y) {
            const float fy = static_cast<float>(y) + 0.5f;
            for (int x = x0; x <= x1; ++x) {
                const float fx = static_cast<float>(x) + 0.5f;
                const float w0 = ((bb.x - fx) * (c.y - fy) - (bb.y - fy) * (c.x - fx)) / area;
                const float w1 = ((c.x - fx) * (a.y - fy) - (c.y - fy) * (a.x - fx)) / area;
                const float w2 = 1.0f - w0 - w1;
                if (w0 < 0 || w1 < 0 || w2 < 0) continue;
                const float z = w0 * a.z + w1 * bb.z + w2 * c.z;
                const std::size_t i = static_cast<std::size_t>(y) * side + static_cast<std::size_t>(x);
                if (z >= depth[i]) continue;
                depth[i] = z;
                rgba[i] = px;
            }
        }
    }
    const QImage big(reinterpret_cast<const uchar*>(rgba.data()), n, n, n * 4, QImage::Format_RGBA8888);
    return big.convertToFormat(QImage::Format_RGBA8888_Premultiplied).scaled(pixels, pixels, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
}

} // namespace canawesome::render
