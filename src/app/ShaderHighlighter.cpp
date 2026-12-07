// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
#include "ShaderHighlighter.hpp"

#include <QRegularExpression>
#include <QSyntaxHighlighter>
#include <QTextCharFormat>
#include <QTextDocument>

#include <vector>

namespace camawesome::app {

namespace {

QTextCharFormat charFormat(const char* colour, bool bold = false, bool italic = false)
{
    QTextCharFormat f;
    f.setForeground(QColor(QString::fromLatin1(colour)));
    if (bold) f.setFontWeight(QFont::DemiBold);
    f.setFontItalic(italic);
    return f;
}

// Colours for the editor's dark background.
class GlslHighlighter : public QSyntaxHighlighter {
public:
    explicit GlslHighlighter(QTextDocument* doc) : QSyntaxHighlighter(doc)
    {
        const auto words = [](const char* list) {
            return QRegularExpression(QStringLiteral("\\b(?:%1)\\b").arg(QString::fromLatin1(list)));
        };
        rules_.push_back({words("if|else|for|while|do|return|break|continue|discard|const|in|out|inout|uniform|struct|"
                                "#define|precision|highp|mediump|lowp"),
                          charFormat("#c586c0", true)});
        rules_.push_back({words("void|bool|int|uint|float|vec2|vec3|vec4|ivec2|ivec3|ivec4|bvec2|bvec3|bvec4|mat2|mat3|mat4|"
                                "sampler2D"),
                          charFormat("#4ec9b0")});
        rules_.push_back({words("iTime|iResolution|iFrame|iMouse|iParams|iColor|iChannel0|iChannel1|fragCoord|fragColor|"
                                "mainImage|hasFace|faceEyes|faceMouth"),
                          charFormat("#9cdcfe", true)});
        rules_.push_back({words("texture|mix|clamp|smoothstep|step|sin|cos|tan|atan|pow|exp|log|sqrt|abs|sign|floor|ceil|"
                                "fract|mod|min|max|length|distance|dot|cross|normalize|reflect|refract"),
                          charFormat("#dcdcaa")});
        rules_.push_back({QRegularExpression(QStringLiteral("\\b\\d+\\.?\\d*(?:[eE][-+]?\\d+)?\\b|\\.\\d+\\b")), charFormat("#b5cea8")});
        rules_.push_back({QRegularExpression(QStringLiteral("//[^\\n]*")), charFormat("#6a9955", false, true)});
        comment_ = charFormat("#6a9955", false, true);
    }

protected:
    void highlightBlock(const QString& text) override
    {
        for (const auto& r : rules_) {
            auto it = r.pattern.globalMatch(text);
            while (it.hasNext()) {
                const auto m = it.next();
                setFormat(static_cast<int>(m.capturedStart()), static_cast<int>(m.capturedLength()), r.format);
            }
        }
        // Block comments, which can span lines.
        static const QRegularExpression open(QStringLiteral("/\\*"));
        static const QRegularExpression close(QStringLiteral("\\*/"));
        setCurrentBlockState(0);
        qsizetype start = previousBlockState() == 1 ? 0 : text.indexOf(open);
        while (start >= 0) {
            const auto m = close.match(text, start);
            const qsizetype length = m.hasMatch() ? m.capturedEnd() - start : text.size() - start;
            if (!m.hasMatch()) setCurrentBlockState(1);
            setFormat(static_cast<int>(start), static_cast<int>(length), comment_);
            start = text.indexOf(open, start + length);
        }
    }

private:
    struct Rule {
        QRegularExpression pattern;
        QTextCharFormat format;
    };
    std::vector<Rule> rules_;
    QTextCharFormat comment_;
};

} // namespace

ShaderHighlighter::ShaderHighlighter(QObject* parent) : QObject(parent) {}

ShaderHighlighter::~ShaderHighlighter()
{
    delete highlighter_; // a QPointer: null if the document went first and took it along
}

void ShaderHighlighter::setDocument(QQuickTextDocument* document)
{
    if (document == document_) return;
    if (highlighter_ != nullptr) {
        delete highlighter_;
    }
    document_ = document;
    if (document_ != nullptr && document_->textDocument() != nullptr) highlighter_ = new GlslHighlighter(document_->textDocument());
    emit documentChanged();
}

} // namespace camawesome::app
