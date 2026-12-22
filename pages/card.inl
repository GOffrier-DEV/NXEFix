// ---- xam's gamer card (control XuiGamerCard, for every page that has one) ----
// 17559's control has 9199's scene classes, elements and frames, so it takes 9199's GamerCard.xur. In SceneCreate, before "ours":
//     WCHAR card[64];
//     if (file && Inside() && CardFile(file, card)) file = card;
// and CardScore(ours) in Look(): 17559 writes the G behind the score, 9199 has a picture there.
static bool CardFile(const WCHAR* file, WCHAR* own)
{
    if (!wcsstr(file, L",gamercrd#GamerCard.xur")) return false;
    return ((int (*)(HANDLE, const WCHAR*, const WCHAR*, WCHAR*, DWORD))0x816C8A48)(SkinModule(), L"skin", L"GamerCard.xur", own, 64) >= 0;
}
static void CardScore(bool ours)            // addi r4, r10, L"%u" / L"%u %lc"
{
    DWORD now = *(const DWORD*)0x81729B84, want = ours ? 0x388AE1A8 : 0x388AE1B0;
    if (now != want && (now == 0x388AE1A8 || now == 0x388AE1B0)) XamPut(0x81729B84, want);
}
