// SPDX-License-Identifier: MIT
#pragma once

#include <QByteArray>
#include <QString>

namespace wh {

// Classic 16-bytes-per-line dump: offset, hex (split 8+8), ASCII.
inline QString hexDump(const QByteArray &data)
{
    static constexpr char kHex[] = "0123456789abcdef";
    QString out;
    out.reserve(data.size() / 16 * 78 + 78);
    for (qsizetype line = 0; line < data.size(); line += 16) {
        out += QStringLiteral("%1  ").arg(line, 8, 16, QLatin1Char('0'));
        for (int j = 0; j < 16; ++j) {
            if (line + j < data.size()) {
                const auto b = static_cast<unsigned char>(data[line + j]);
                out += QLatin1Char(kHex[b >> 4]);
                out += QLatin1Char(kHex[b & 0x0F]);
                out += QLatin1Char(' ');
            } else {
                out += QStringLiteral("   ");
            }
            if (j == 7) out += QLatin1Char(' ');
        }
        out += QLatin1Char(' ');
        for (int j = 0; j < 16 && line + j < data.size(); ++j) {
            const auto c = static_cast<unsigned char>(data[line + j]);
            out += (c >= 0x20 && c < 0x7F) ? QLatin1Char(char(c)) : QLatin1Char('.');
        }
        out += QLatin1Char('\n');
    }
    return out;
}

} // namespace wh
