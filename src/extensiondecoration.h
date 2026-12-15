#pragma once

#include <QColor>
#include <QString>

// A mark an extension puts on an editor (see NsEditorDecoration in extension_api.h). Lines and columns
// are 1-based; an underline's end column is exclusive.
struct ExtensionDecoration
{
    enum Kind { GutterBar = 1, LineBackground = 2, InlineText = 3, Underline = 4 };
    int kind = GutterBar;
    int line = 1;
    int column = 1;
    int endLine = 0;          // 0 = same line
    int endColumn = 0;        // 0 = end of line
    QColor color;
    QString text;
    QString tooltip;
};
