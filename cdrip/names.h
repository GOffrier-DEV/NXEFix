// Texts and file names. FATX takes 42 characters of ASCII without "*+,/:;<=>?\| in a name.
#pragma once
enum { NAME_MAX_ = 42 };

static unsigned Decode(const char*& p)              // one character of UTF-8, 0 at the end
{
    const unsigned char c = (unsigned char)*p;
    if (!c) return 0;
    p++;
    if (c < 0x80) return c;
    unsigned more = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : 0, v = c & (0x3F >> more);
    if (!more) return 0xFFFD;
    for (; more; more--, p++) {
        if (((unsigned char)*p & 0xC0) != 0x80) return 0xFFFD;
        v = v << 6 | ((unsigned char)*p & 63);
    }
    return v;
}
static void Widen(WCHAR* to, unsigned room, const char* text)
{
    unsigned n = 0;
    while (const unsigned c = Decode(text)) {
        if (n + (c > 0xFFFF ? 2 : 1) >= room) break;
        if (c > 0xFFFF) {
            to[n++] = (WCHAR)(0xD7C0 + (c >> 10));
            to[n++] = (WCHAR)(0xDC00 | (c & 0x3FF));
        } else to[n++] = (WCHAR)c;
    }
    memset(to + n, 0, (room - n) * sizeof(WCHAR));
}
static void Latin(char* to, unsigned room, const char* text)        // Latin-1 to UTF-8
{
    unsigned n = 0;
    for (; *text && n + 2 < room; text++) {
        const unsigned char c = (unsigned char)*text;
        if (c < 0x80) to[n++] = (char)c;
        else {
            to[n++] = (char)(0xC0 | c >> 6);
            to[n++] = (char)(0x80 | (c & 63));
        }
    }
    to[n] = 0;
}

// The nearest name FATX takes. False when most of the letters have no counterpart (Japanese, Russian, ..).
static bool Plain(char* to, unsigned room, const char* text)
{
    static const char kFrom20[] = " !'#$%&'() - -.-" "0123456789- (-) ";
    static const char kFromC0[] =
        "AAAAAAACEEEEIIIIDNOOOOOxOUUUUYTsaaaaaaaceeeeiiiidnooooo-ouuuuyty"
        "AaAaAaCcCcCcCcDdDdEeEeEeEeEeGgGgGgGgHhHhIiIiIiIiIiIiJjKkkLlLlLlLlLl"
        "NnNnNnnNnOoOoOoOoRrRrRrSsSsSsSsTtTtTtUuUuUuUuUuUuWwYyYZzZzZzs";
    static_assert(sizeof(kFrom20) == 0x20 + 1, "20..3F");
    static_assert(sizeof(kFromC0) == 64 + 128 + 1, "Latin-1 and Latin Extended-A");
    unsigned n = 0, kept = 0, lost = 0;
    while (const unsigned c = Decode(text)) {
        char out[4] = { 0 };
        if (c == 0xC6 || c == 0xE6) strcpy(out, c == 0xC6 ? "AE" : "ae");
        else if (c == 0x152 || c == 0x153) strcpy(out, c == 0x152 ? "OE" : "oe");
        else if (c == 0xDF) strcpy(out, "ss");
        else if (c == 0xDE || c == 0xFE) strcpy(out, c == 0xDE ? "Th" : "th");
        else if (c == 0x2026) strcpy(out, "...");
        else if (c >= 0x2018 && c <= 0x201F) out[0] = '\'';
        else if (c >= 0x2010 && c <= 0x2015) out[0] = '-';
        else if (c < 0x20 || c == 0x7F || c == 0xA0 || (c >= 0x2000 && c < 0x2010) || c == 0x3000) out[0] = ' ';
        else if (c < 0x40) out[0] = kFrom20[c - 0x20];
        else if (c < 0x7F) out[0] = c == '\\' || c == '|' ? '-' : (char)c;
        else if (c >= 0xC0 && c < 0x180) out[0] = kFromC0[c - 0xC0];
        else if (c >= 0xA0 && c < 0xC0) continue;
        else { lost++; continue; }
        if ((out[0] >= '0' && out[0] <= '9') || (out[0] | 32) >= 'a' && (out[0] | 32) <= 'z') kept++;
        for (const char* o = out; *o; o++) {
            if (*o == ' ' && (!n || to[n - 1] == ' ')) continue;
            if (*o == '.' && !n) continue;
            if (n + 1 < room) to[n++] = *o;
        }
    }
    while (n && (to[n - 1] == ' ' || to[n - 1] == '.')) n--;
    to[n] = 0;
    return kept && kept > lost;
}

static void ArtistName(char (&to)[NAME_MAX_ + 1], const disc360_musicbrainz_metadata* album)
{
    if (album && *album->artist) {
        if (Plain(to, sizeof(to), album->artist) || Plain(to, sizeof(to), album->album_artist_sort)) return;    // "Utada, Hikaru"
        if (*album->album_artist_ids) { sprintf_s(to, sizeof(to), "Artist %.8s", album->album_artist_ids); return; }
    }
    strcpy(to, "Unknown Artist");
}
static void AlbumName(char (&to)[NAME_MAX_ + 1], const disc360_musicbrainz_metadata* album, const disc360_toc& toc, DWORD copy)
{
    if (!album || !*album->album || !Plain(to, sizeof(to), album->album)) {
        if (album && *album->release_id) sprintf_s(to, sizeof(to), "Album %.8s", album->release_id);
        else {                                      // tells discs without a name apart
            DWORD id = 2166136261u;
            for (DWORD i = 0; i < toc.count; i++) id = (id ^ toc.tracks[i].end_lba) * 16777619u;
            sprintf_s(to, sizeof(to), "Unknown Album %08X", (unsigned)id);
        }
    }
    if (copy < 2) return;
    char tail[8];
    sprintf_s(tail, sizeof(tail), " (%u)", (unsigned)copy);
    size_t n = strlen(to);
    if (n > NAME_MAX_ - strlen(tail)) n = NAME_MAX_ - strlen(tail);
    while (n && (to[n - 1] == ' ' || to[n - 1] == '.')) n--;
    strcpy(to + n, tail);
}
static void FileName(char (&to)[NAME_MAX_ + 1], const disc360_musicbrainz_metadata* album, DWORD index, DWORD number, const char* extension)
{
    char title[NAME_MAX_ + 1], head[16];
    if (album && album->disc_total > 1) sprintf_s(head, sizeof(head), "%u-%02u", (unsigned)album->disc_number % 1000, (unsigned)number);
    else sprintf_s(head, sizeof(head), "%02u", (unsigned)number);
    const unsigned room = (unsigned)(NAME_MAX_ - strlen(head) - 1 - strlen(extension));
    if (!album || !Plain(title, room + 1, album->tracks[index].title)) strcpy(title, "Track");
    sprintf_s(to, sizeof(to), "%s %s%s", head, title, extension);
}
