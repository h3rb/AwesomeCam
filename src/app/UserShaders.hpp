// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QString>
#include <QVariantList>

// Shader presets for the "shader" filter (core/Filters.hpp): the built-in examples, the user's own (saved in the
// data folder's "shaders", shared by every project), and extensions (a folder in plugins/ holding a .glsl).
// A preset is a .glsl file; a first line "// name: ..." names it, else its file name does.
namespace canawesome::app {

// The folder the user's presets are saved in (made when first saved to).
QString userShadersDir();

// Every preset: {name, code, source ("Built in", "Yours" or the extension's folder), path ("" for built-in ones)}.
QVariantList shaderPresets();

// Saves `code` as the user's preset `name` (replacing one of that name). The file's path, or "" when it failed.
QString saveShaderPreset(const QString& name, const QString& code);

// Deletes one of the user's presets (only from userShadersDir()).
bool removeShaderPreset(const QString& path);

} // namespace canawesome::app
