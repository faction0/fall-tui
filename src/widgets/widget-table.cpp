#include "widgets.hpp"
#include <algorithm>
#include <limits>
#include <vector>

namespace {
  std::string PadRightCells(const std::string &text, uint32_t targetWidth) {
    const uint32_t cells = static_cast<uint32_t>(StringSizes(text).at(1));
    return cells >= targetWidth ? text : text + std::string(targetWidth - cells, ' ');
  }

  void AppendBorderLine(std::string                 &out,
                        const std::vector<uint32_t> &colWidths,
                        const char*                  left,
                        const char*                  mid,
                        const char*                  right,
                        const char*                  horiz) {
    out.append(left, 3);
    for (size_t c = 0; c < colWidths.size(); c++) {
      const uint32_t CELLSPAN = SaturatingAdd32(colWidths.at(c), 2);
      for (uint32_t k = 0; k < CELLSPAN; k++) out.append(horiz, 3);
      out.append(c + 1 < colWidths.size() ? mid : right, 3);
    }
  }

  void AppendDataRow(std::string                    &out,
                     const std::vector<std::string> &cells,
                     const std::vector<uint32_t>    &colWidths,
                     const char*                     vert) {
    out.append(vert, 3);
    for (size_t c = 0; c < colWidths.size(); c++) {
      out += ' ';
      if (c < cells.size())
        out.append(PadRightCells(cells.at(c), colWidths.at(c)));
      else
        out.append(colWidths.at(c), ' ');
      out += ' ';
      out.append(vert, 3);
    }
  }
}  // namespace

std::vector<uint32_t> TableColumnWidths(const std::vector<std::string>              &headers,
                                        const std::vector<std::vector<std::string>> &rows) {
  size_t colCount = headers.size();
  for (const auto &row : rows) {
    if (row.size() > colCount)
      colCount = row.size();
  }

  std::vector<uint32_t> widths(colCount, 1);

  for (size_t c = 0; c < headers.size(); c++) {
    const uint32_t cells = static_cast<uint32_t>(StringSizes(headers.at(c)).at(1));
    if (cells > widths.at(c))
      widths.at(c) = cells;
  }

  for (const auto &row : rows) {
    for (size_t c = 0; c < row.size(); c++) {
      const uint32_t cells = static_cast<uint32_t>(StringSizes(row.at(c)).at(1));
      if (cells > widths.at(c))
        widths.at(c) = cells;
    }
  }

  return widths;
}

uint32_t TableTotalWidth(const std::vector<uint32_t> &colWidths) {
  if (colWidths.empty())
    return 0;

  uint32_t total = 1;
  for (uint32_t w : colWidths) total = SaturatingAdd32(total, SaturatingAdd32(w, 3));
  return total;
}

uint32_t TableTotalHeight(bool hasHeaders, size_t rowCount) {
  if (!hasHeaders && rowCount == 0)
    return 0;

  uint32_t total = 2;  // top + bottom borders
  if (hasHeaders) {
    total += 1;  // header row
    if (rowCount > 0)
      total += 1;  // separator row between header and body
  }
  const uint32_t uRowCount = rowCount > std::numeric_limits<uint32_t>::max()
                               ? std::numeric_limits<uint32_t>::max()
                               : static_cast<uint32_t>(rowCount);

  return SaturatingAdd32(total, uRowCount);
}

TableWidget::TableWidget(const std::vector<std::string>              &headers,
                         const std::vector<std::vector<std::string>> &rows) {
  using namespace Charset::Indexes;
  const auto &SET = Charset::SETS.at(0);

  const bool                  HasHeaders = !headers.empty();
  const std::vector<uint32_t> colWidths  = TableColumnWidths(headers, rows);

  this->a.x = Frame::cur.x;
  this->a.y = Frame::cur.y;
  this->a.w = TableTotalWidth(colWidths);
  this->a.h = TableTotalHeight(HasHeaders, rows.size());

  this->iid = currentWidgetIID++;

  if (this->a.w == 0 || this->a.h == 0)
    return;

  uint32_t rowOffset = 0;
  this->str          = "";

  // Top border
  AppendBorderLine(this->str, colWidths, &SET.at(TL), &SET.at(HB), &SET.at(TR), &SET.at(H));
  rowOffset++;

  // Optional header row (+ separator if there are body rows)
  if (HasHeaders) {
    this->str.append(VT_CUR_POS(this->a.x, this->a.y + rowOffset));
    AppendDataRow(this->str, headers, colWidths, &SET.at(V));
    rowOffset++;

    if (!rows.empty()) {
      this->str.append(VT_CUR_POS(this->a.x, this->a.y + rowOffset));
      AppendBorderLine(this->str, colWidths, &SET.at(VR), &SET.at(A), &SET.at(VL), &SET.at(H));
      rowOffset++;
    }
  }

  // Body rows
  for (const auto &row : rows) {
    this->str.append(VT_CUR_POS(this->a.x, this->a.y + rowOffset));
    AppendDataRow(this->str, row, colWidths, &SET.at(V));
    rowOffset++;
  }

  // Bottom border
  this->str.append(VT_CUR_POS(this->a.x, this->a.y + rowOffset));
  AppendBorderLine(this->str, colWidths, &SET.at(BL), &SET.at(HT), &SET.at(BR), &SET.at(H));
}

namespace {
  void AppendGridBorderLine(std::string                 &out,
                            const std::vector<uint32_t> &colWidths,
                            const char*                  left,
                            const char*                  mid,
                            const char*                  right,
                            const char*                  horiz) {
    out.append(left, 3);
    for (size_t c = 0; c < colWidths.size(); c++) {
      for (uint32_t k = 0; k < colWidths.at(c); k++) out.append(horiz, 3);
      out.append(c + 1 < colWidths.size() ? mid : right, 3);
    }
  }

  void AppendGridRowLine(std::string &out, const std::vector<uint32_t> &colWidths, const char* vert) {
    out.append(vert, 3);
    for (size_t c = 0; c < colWidths.size(); c++) {
      out.append(colWidths.at(c), ' ');
      out.append(vert, 3);
    }
  }
}  // namespace

uint32_t TableGridWidth(const std::vector<uint32_t> &colWidths) {
  if (colWidths.empty())
    return 0;

  uint32_t total = 1;
  for (uint32_t w : colWidths) total = SaturatingAdd32(total, SaturatingAdd32(w, 1));
  return total;
}

uint32_t TableGridHeight(const std::vector<uint32_t> &rowHeights) {
  if (rowHeights.empty())
    return 0;

  uint32_t total = 1;
  for (uint32_t h : rowHeights) total = SaturatingAdd32(total, SaturatingAdd32(h, 1));
  return total;
}

TableWidget::TableWidget(const std::vector<uint32_t> &colWidths,
                         const std::vector<uint32_t> &rowHeights,
                         fat::Position                origin) {
  using namespace Charset::Indexes;
  const auto &SET = Charset::SETS.at(0);

  this->a.x = origin.x;
  this->a.y = origin.y;
  this->a.w = TableGridWidth(colWidths);
  this->a.h = TableGridHeight(rowHeights);
  this->iid = currentWidgetIID++;

  if (this->a.w == 0 || this->a.h == 0)
    return;

  uint32_t yOff = 0;
  this->str     = "";

  AppendGridBorderLine(this->str, colWidths, &SET.at(TL), &SET.at(HB), &SET.at(TR), &SET.at(H));
  yOff++;

  for (size_t r = 0; r < rowHeights.size(); r++) {
    for (uint32_t line = 0; line < rowHeights.at(r); line++) {
      this->str.append(VT_CUR_POS(this->a.x, this->a.y + yOff));
      AppendGridRowLine(this->str, colWidths, &SET.at(V));
      yOff++;
    }

    const bool IsLast = (r + 1 == rowHeights.size());
    this->str.append(VT_CUR_POS(this->a.x, this->a.y + yOff));
    AppendGridBorderLine(this->str,
                         colWidths,
                         IsLast ? &SET.at(BL) : &SET.at(VR),
                         IsLast ? &SET.at(HT) : &SET.at(A),
                         IsLast ? &SET.at(BR) : &SET.at(VL),
                         &SET.at(H));
    yOff++;
  }
}

bool TableWidget::Different(const WidgetBase* o) const {
  if (WidgetBase::Different(o))
    return true;

  return this->str != o->str;
}