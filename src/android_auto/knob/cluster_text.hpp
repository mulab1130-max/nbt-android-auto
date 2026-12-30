// cluster_text.hpp - the street name for the 6WB cluster's top line (nbt_cluster: HUDTerminal 210, field 0x1A), as the
// MOST string the cluster gets: its coding byte, the text, its end.
//
// Until 2026-12-11 every street went as ISO-8859-15 (coding 01, car-verified on the 6WB, umlauts ok) and every
// character outside it became '?': Chinese (JayJay3071/nbt-android-auto #11, #38), Korean (#71) and Romanian ă / ș / ț
// (#54) street names showed as "????". Now:
//   - a street whose characters all have a byte in ISO-8859-15 goes as before, [01][text][00], byte for byte;
//   - any other street goes as UTF-16BE, [00][text][00 00] (MOST string coding 00). The HMI sends the 6WB its own
//     list texts so (kombi_list.hpp, car traces 2026-12-03), and an NBT Evo project's 6WB street names in UTF-16 showed
//     Chinese on the car (st1ng/nbtevo-carplay-advanced #24, #26). Not car-tested here.
//   - the 6WB reads coding 01 as Latin-1 (ISO-8859-1), not ISO-8859-15 (car 2026-12-13, F10 6WB, Lithuanian streets:
//     "P. Lukšio g." showed as "P. Luk¨io g." and "S. Žukausko g." as "S. ´ukausko g.", Latin-1's ¨ and ´ at the bytes
//     A8 and B4 that ISO-8859-15 gives š and Ž). So only Latin-1 letters go as one byte; Š š Ž ž Œ œ Ÿ € (where
//     ISO-8859-15 differs) send the street in UTF-16, which showed š ė ų ę č right on the same car (2026-12-12).
// The field shows about 15 characters and cuts on the left: fitStreet works on characters; in the UTF-16 text a CJK or
// Hangul character counts as two (as wide as two Latin ones in the fonts that have them; the cluster's not measured).
#pragma once
#include <stddef.h>
#include <string>
#include <vector>

namespace ctext {

// UTF-8 -> code points. As toIso did: a byte that starts no sequence is left out, and so is a sequence cut off at the
// end (aa_video_capture.cpp cuts the road at 120 bytes); a broken or overlong sequence, a surrogate, a NUL or a code
// point outside the BMP is '?'
inline std::vector<unsigned> codePoints(const std::string& s) {
    std::vector<unsigned> o;
    for (size_t i = 0; i < s.size();) {
        const unsigned char c = (unsigned char)s[i];
        unsigned cp = c, len = 1, min = 0;
        if (c < 0x80) {}
        else if ((c & 0xE0) == 0xC0) { len = 2; cp = c & 0x1F; min = 0x80; }
        else if ((c & 0xF0) == 0xE0) { len = 3; cp = c & 0x0F; min = 0x800; }
        else if ((c & 0xF8) == 0xF0) { len = 4; cp = c & 0x07; min = 0x10000; }
        else { ++i; continue; }
        if (i + len > s.size()) break;
        for (unsigned k = 1; k < len; ++k) {
            const unsigned char d = (unsigned char)s[i + k];
            if ((d & 0xC0) != 0x80) { len = k; cp = '?'; min = 0; break; }
            cp = (cp << 6) | (d & 0x3F);
        }
        if (cp < min || cp == 0 || cp > 0xFFFF || (cp >= 0xD800 && cp <= 0xDFFF)) cp = '?';
        o.push_back(cp);
        i += len;
    }
    return o;
}

// the character's byte in Latin-1 (what the 6WB shows for coding 01, see above), 0 if it has none
inline unsigned char isoByte(unsigned cp) {
    return cp && (cp < 0x80 || (cp >= 0xA0 && cp <= 0xFF)) ? (unsigned char)cp : 0;
}

// columns of the field a character takes: two for CJK and Hangul
inline int width(unsigned c) {
    return (c >= 0x1100 && c <= 0x115F) || (c >= 0x2E80 && c <= 0xA4CF && c != 0x303F) || (c >= 0xAC00 && c <= 0xD7A3) ||
           (c >= 0xF900 && c <= 0xFAFF) || (c >= 0xFE30 && c <= 0xFE4F) || (c >= 0xFF00 && c <= 0xFF60) ||
           (c >= 0xFFE0 && c <= 0xFFE6) ? 2 : 1;
}
inline int width(const std::vector<unsigned>& s, size_t n) { int w = 0; for (size_t i = 0; i < n; ++i) w += width(s[i]); return w; }

inline size_t find(const std::vector<unsigned>& s, const char* latin1) {   // latin1: one byte per character
    const size_t n = std::string(latin1).size();
    for (size_t p = 0; p + n <= s.size(); ++p) {
        size_t k = 0;
        while (k < n && s[p + k] == (unsigned char)latin1[k]) ++k;
        if (k == n) return p;
    }
    return std::string::npos;
}

// cut s to at most maxCols display columns, on a word boundary when that keeps at least 6 columns, else hard at
// hardCols; trailing spaces and dashes go
inline std::vector<unsigned> fitWidth(std::vector<unsigned> s, int maxCols, int hardCols) {
    if (width(s, s.size()) <= maxCols) return s;
    size_t cut = std::string::npos;                  // whole words only: the last space with at most maxCols columns before it
    for (size_t i = 0; i < s.size() && width(s, i) <= maxCols; ++i)
        if (s[i] == ' ') cut = i;
    if (cut == std::string::npos || width(s, cut) < 6)
        for (cut = 0; cut < s.size() && width(s, cut + 1) <= hardCols; ++cut) {}
    s.resize(cut);
    while (!s.empty() && (s[s.size() - 1] == ' ' || s[s.size() - 1] == '-')) s.erase(s.end() - 1);
    return s;
}

// the 6WB field shows about 15 characters and cuts on the left (as nbt_cluster's fitStreet until 2026-12-11, on
// bytes); the 6WA HUD's top line 21 (maxCols)
inline std::vector<unsigned> fitStreet(std::vector<unsigned> s, int maxCols = 15) {
    const char* longForms[] = { "stra\xDF" "e", "Stra\xDF" "e", "strasse", "Strasse" };
    for (int i = 0; i < 4; ++i) {                    // "...straße" -> "...str."
        const size_t p = find(s, longForms[i]);
        if (p == std::string::npos) continue;
        const char* shortForm = i % 2 ? "Str." : "str.";
        s.erase(s.begin() + p, s.begin() + p + std::string(longForms[i]).size());
        s.insert(s.begin() + p, shortForm, shortForm + 4);
    }
    if (width(s, s.size()) <= maxCols) return s;
    if (find(s, "Richtung ") == 0) s.erase(s.begin(), s.begin() + 9);   // "Richtung Rhönstr." -> "Rhönstr."
    return fitWidth(s, maxCols, maxCols - 1);
}

// [coding][text][end]: [01][Latin-1][00] when every character has a byte there, else [00][UTF-16BE][00 00]
inline std::string coded(const std::vector<unsigned>& s) {
    bool iso = true;
    for (size_t i = 0; i < s.size() && iso; ++i) iso = isoByte(s[i]) != 0;
    std::string o(1, iso ? '\x01' : '\x00');
    for (size_t i = 0; i < s.size(); ++i) {
        if (iso) o += (char)isoByte(s[i]);
        else { o += (char)(s[i] >> 8); o += (char)(s[i] & 0xFF); }
    }
    o += '\0';
    if (!iso) o += '\0';
    return o;
}
inline bool wide(const std::string& codedText) { return !codedText.empty() && codedText[0] == '\0'; }

// Trim leading/trailing spaces and clause/sub-clause punctuation (',' / '·' / '/').
inline bool isClauseSep(unsigned c) { return c == ','; }
inline bool isSubSep(unsigned c) { return c == 0x00B7 || c == '/'; }
inline std::vector<unsigned> trimRoad(const std::vector<unsigned>& s, size_t a, size_t b) {
    while (a < b && (s[a] == ' ' || isClauseSep(s[a]) || isSubSep(s[a]))) ++a;
    while (b > a && (s[b - 1] == ' ' || isClauseSep(s[b - 1]) || isSubSep(s[b - 1]))) --b;
    return std::vector<unsigned>(s.begin() + a, s.begin() + b);
}
// Standalone direction suffixes ("방면", "방향", "쪽") carry no destination info on their own page.
inline bool isOrphanSuffix(const std::vector<unsigned>& s) {
    return (s.size() == 2 && s[0] == 0xBC29 && (s[1] == 0xBA74 || s[1] == 0xD5A5)) ||
           (s.size() == 1 && s[0] == 0xCABD);
}
inline bool endsWith2(const std::vector<unsigned>& s, size_t n, unsigned a, unsigned b) {
    return n >= 2 && s[n - 2] == a && s[n - 1] == b;
}
// Recognizes a leading road/junction name ("올림픽대로", "강변북로", "한남대교", "유성IC", "서대전네거리", etc.)
// so that when a multi-page clause must split, we break right after the road name instead of gluing the first
// destination word onto it ("올림픽대로 잠실 강남 방면" -> "[올림픽대로]" | "[잠실 강남 방면]").
inline bool isRoadHead(const std::vector<unsigned>& c, size_t end) {
    if (end < 2) return false;
    const unsigned last = c[end - 1];
    if (last == 0xB85C || last == 0xAE38 || last == 0xAD50) return true;  // 로, 길, 교
    if (endsWith2(c, end, 0xD130, 0xB110)) return true;                   // 터널
    if (endsWith2(c, end, 0xCC28, 0xB3C4)) return true;                   // 차도 (지하차도/고가차도)
    if (endsWith2(c, end, 0xACE0, 0xAC00)) return true;                   // 고가
    if (endsWith2(c, end, 0xAC70, 0xB9AC)) return true;                   // 거리 (네거리/사거리/삼거리)
    if (endsWith2(c, end, 'I', 'C') || endsWith2(c, end, 'J', 'C') || endsWith2(c, end, 'T', 'G')) return true;
    if (end >= 3 && c[end - 3] == 'J' && c[end - 2] == 'C' && c[end - 1] == 'T') return true;
    return false;
}
inline bool shouldGlueNext(const std::vector<unsigned>& c, size_t nextPos) {
    if (nextPos >= c.size()) return true;
    const unsigned ch = c[nextPos];
    if (ch >= '0' && ch <= '9') return true;                              // e.g. "둔산남로 105번길", "종로 3가"
    if (ch == 0xCABD) return true;                                        // 쪽
    if (nextPos + 1 < c.size() && ch == 0xBC29 && (c[nextPos + 1] == 0xBA74 || c[nextPos + 1] == 0xD5A5))
        return true;                                                      // 방면 / 방향
    return false;
}

// F11 6WA HUD road paging: fit up to maxCols (default 16 cols = 8 Hangul glyphs
// or 7 Hangul + spaces, well inside the 21-col HUD top line). Split on commas
// first, separate a leading road/junction name from its destination list when a
// clause overflows, keep short '·'/'/' pairs intact unless a single token exceeds
// maxCols, and drop orphan trailing "방면"/"방향"/"쪽" pages.
inline std::vector<unsigned> roadPagePoints(const std::string& utf8, unsigned page, int maxCols, int fieldCols) {
    const std::vector<unsigned> raw = codePoints(utf8);
    const std::vector<unsigned> s = trimRoad(raw, 0, raw.size());
    const int cols = width(s, s.size());
    if (cols <= maxCols || cols == (int)s.size()) return fitStreet(s, fieldCols);

    // 1) Split into trimmed clauses on ','
    std::vector<std::vector<unsigned> > clauses;
    size_t start = 0;
    for (size_t i = 0; i <= s.size(); ++i) {
        if (i == s.size() || isClauseSep(s[i])) {
            std::vector<unsigned> c = trimRoad(s, start, i);
            if (!c.empty()) clauses.push_back(c);
            start = i + 1;
        }
    }
    if (clauses.empty()) return fitStreet(s, fieldCols);

    // 2) Paginate each clause by semantic road-head + word boundaries ('·'/'/' as secondary break only if needed)
    std::vector<std::vector<unsigned> > pages;
    for (size_t ci = 0; ci < clauses.size(); ++ci) {
        const std::vector<unsigned>& c = clauses[ci];
        if (width(c, c.size()) <= maxCols) {
            pages.push_back(c);
            continue;
        }
        const size_t clauseBase = pages.size();
        size_t pos = 0;
        // If the clause starts with a road/junction name followed by destination words, give the road name its own page.
        size_t firstSpace = 0;
        while (firstSpace < c.size() && c[firstSpace] != ' ') ++firstSpace;
        if (firstSpace > 0 && firstSpace < c.size() && width(c, firstSpace) <= maxCols &&
            isRoadHead(c, firstSpace)) {
            size_t nextPos = firstSpace;
            while (nextPos < c.size() && c[nextPos] == ' ') ++nextPos;
            if (!shouldGlueNext(c, nextPos)) {
                std::vector<unsigned> head = trimRoad(c, 0, firstSpace);
                if (!head.empty()) pages.push_back(head);
                pos = nextPos;
            }
        }
        while (pos < c.size()) {
            while (pos < c.size() && (c[pos] == ' ' || isSubSep(c[pos]))) ++pos;
            if (pos >= c.size()) break;
            size_t fitEnd = pos;
            int used = 0;
            size_t lastSpace = std::string::npos;
            size_t lastSubSep = std::string::npos;
            while (fitEnd < c.size() && used + width(c[fitEnd]) <= maxCols) {
                if (c[fitEnd] == ' ' && used >= 4) lastSpace = fitEnd;
                else if (isSubSep(c[fitEnd]) && used >= 4) lastSubSep = fitEnd;
                used += width(c[fitEnd]);
                ++fitEnd;
            }
            if (fitEnd == pos) { fitEnd = pos + 1; }  // safety: always advance
            size_t cut = fitEnd;
            if (fitEnd < c.size() && c[fitEnd] != ' ' && !isSubSep(c[fitEnd])) {
                if (lastSpace != std::string::npos) cut = lastSpace;
                else if (lastSubSep != std::string::npos) cut = lastSubSep;
            }
            // If this is the final tiny sliver (<= 2 glyphs) of an unbroken word, overlap cleanly
            size_t first = pos;
            if (cut == c.size() && first > 0 && cut - first <= 2) {
                int tailUsed = 0;
                for (size_t j = first; j < cut; ++j) tailUsed += width(c[j]);
                while (first > 0 && c[first - 1] != ' ' && !isSubSep(c[first - 1]) &&
                       tailUsed + width(c[first - 1]) <= maxCols) {
                    tailUsed += width(c[--first]);
                }
            }
            std::vector<unsigned> chunk = trimRoad(c, first, cut);
            if (!chunk.empty()) pages.push_back(chunk);
            pos = cut;
        }
        if (pages.size() > clauseBase + 1 && isOrphanSuffix(pages.back())) {
            pages.pop_back();
        }
        // Rebalance a tiny trailing word (<= 4 cols, e.g. "출구", "진입", "램프") when pulling the preceding
        // word onto the last page keeps the last page within maxCols and leaves the preceding page >= 4 cols.
        if (pages.size() > clauseBase + 1 && width(pages.back(), pages.back().size()) <= 4) {
            std::vector<unsigned>& prev = pages[pages.size() - 2];
            std::vector<unsigned>& last = pages.back();
            size_t sp = std::string::npos;
            for (size_t i = prev.size(); i > 0; --i) {
                if (prev[i - 1] == ' ') { sp = i - 1; break; }
            }
            if (sp != std::string::npos) {
                std::vector<unsigned> newPrev = trimRoad(prev, 0, sp);
                std::vector<unsigned> moved = trimRoad(prev, sp + 1, prev.size());
                if (width(newPrev, newPrev.size()) >= 4 && !moved.empty()) {
                    const int newLastCols = width(moved, moved.size()) + 1 + width(last, last.size());
                    if (newLastCols <= maxCols) {
                        std::vector<unsigned> combined = moved;
                        combined.push_back(' ');
                        combined.insert(combined.end(), last.begin(), last.end());
                        prev = newPrev;
                        last = combined;
                    }
                }
            }
        }
    }
    if (pages.empty()) return fitStreet(s, fieldCols);
    return pages[page % pages.size()];
}

inline std::string roadPage(const std::string& utf8, unsigned page, int maxCols = 16, bool tja = false) {
    // Select the page first. The fixed prefix must never become a page of its own.
    std::vector<unsigned> line = roadPagePoints(utf8, page, maxCols, tja ? 17 : 21);
    if (tja) {
        const char prefix[] = "TJA ";
        line.insert(line.begin(), prefix, prefix + 4);
    }
    return coded(line);
}

// a street from the phone (UTF-8) for the top line (maxCols: 15 on the 6WB, 21 on the 6WA HUD)
inline std::string street(const std::string& utf8, int maxCols = 15) { return coded(fitStreet(codePoints(utf8), maxCols)); }

}  // namespace ctext
