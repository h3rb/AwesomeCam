// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QObject>
#include <QPointer>
#include <QQuickTextDocument>
#include <QSyntaxHighlighter>
#include <QtQml/qqmlregistration.h>

namespace canawesome::app {

// Colours GLSL in a TextArea, for the shader code editor: keywords, types, the ShaderToy names (iTime,
// iChannel0...), numbers and comments. Set `document` to the TextArea's textDocument.
class ShaderHighlighter : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QQuickTextDocument* document READ document WRITE setDocument NOTIFY documentChanged)

public:
    explicit ShaderHighlighter(QObject* parent = nullptr);
    ~ShaderHighlighter() override;

    QQuickTextDocument* document() const { return document_; }
    void setDocument(QQuickTextDocument* document);

signals:
    void documentChanged();

private:
    QPointer<QQuickTextDocument> document_;
    QPointer<QSyntaxHighlighter> highlighter_; // a child of the text document
};

} // namespace canawesome::app
