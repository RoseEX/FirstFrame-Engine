#pragma once
#include "simulation/character.hpp"

namespace firstframe {
struct SpriteSheetGrid {
    int columns = 1, rows = 1;
    int margin_x = 0, margin_y = 0, spacing_x = 0, spacing_y = 0;
    bool column_first = false;

    Rect cell(int index, int image_width, int image_height) const {
        const int content_width = image_width - 2 * margin_x - (columns - 1) * spacing_x;
        const int content_height = image_height - 2 * margin_y - (rows - 1) * spacing_y;
        if (content_width < columns || content_height < rows ||
            content_width % columns || content_height % rows) return {0, 0, 0, 0};
        const int width = content_width / columns, height = content_height / rows;
        const int column = column_first ? index / rows : index % columns;
        const int row = column_first ? index % rows : index / columns;
        return {margin_x + column * (width + spacing_x), margin_y + row * (height + spacing_y), width, height};
    }

    int index(int column, int row) const { return column_first ? column * rows + row : row * columns + column; }
};
}
