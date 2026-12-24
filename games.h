// A large library of game folders. gameindex.inl (in packages.cpp) knows them, gamelib.inl (in dashftp.cpp) puts them into the 9199 dash.
#pragma once
struct GameRec {
    DWORD id;                               // hash of the folder's path: the PRISM_ name's number
    DWORD title;                            // title id; homebrew without one, or with another's: a number of its own
    ULONGLONG created;                      // of the folder
    DWORD media, stamp;                     // media id, homebrew: its own title id or 0; size and time of default.xex or .xbe
    volatile DWORD icon;                    // where its picture is in games.icn. 0: not looked for yet, 1: it has none
    WORD iconLength;
    volatile BYTE hidden;                   // deleted in the dash: gone until the dash starts again
    BYTE disc;                              // 1, 2, .. of a game with several; ORIGINAL; HOMEBREW; MAYBE
    DWORD path;                             // place in GameIndex::text: Game or Group\Game. With a \ in front it is in the folder for original Xbox games,
                                            // with a / in the one for homebrew, and then the .xex is part of it
};
#define ORIGINAL 255                        // GameRec::disc of an original Xbox game: default.xbe
#define HOMEBREW 254
#define MAYBE    253                        // a game unless xboxunity.net has it as homebrew
static __forceinline DWORD GameType(const GameRec* g) { return g->disc == ORIGINAL ? 0x5000 : 0x7000; }        // the dash's and xam's type of content
struct GameIndex {
    volatile LONG refs;
    int count;                              // sorted by title id and id, as the dash's own list of content is
    DWORD textSize;
    GameRec* games;
    char* text;
};
GameIndex* GamesGrab();                     // NULL: none (yet), or not in the dash. Give it back with GamesPut
void GamesPut(GameIndex*);
GameRec* GamesFind(GameIndex*, DWORD id);
void GamesHide(DWORD id);                   // deleted in the dash
void GameTitle(WCHAR* to, const char* name);    // 64 characters
bool HomebrewPackage(DWORD title);           // this title id is that of an installed package with homebrew in it
bool HomebrewThere();                        // there is any homebrew
void GameShown(WCHAR* to, const GameIndex*, const GameRec*);        // its name in the dash, 64 characters
bool GamesReady(DWORD wait);                // the saved index is there, or there is none
const WCHAR* GameIcon(DWORD id);            // a locator of its picture, NULL: none or not there yet
void GamesStart();                          // on a thread of the dash
void GamesHome();                           // the home page is up: time to look for changes
void GamesReset();                          // a new dash
void GamesChanged();                        // gamelib.inl: the dash reads its content again
void GamesIconLate();                       // a picture came after its row was drawn
