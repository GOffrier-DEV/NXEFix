// What the 9199 dash shares with the pages (dashcalls.inl). Included by guide.cpp.
bool GuideReady() { return g_ready && g_there[0] && g_failed[0] < 2; }
int DashMessenger(DWORD user, DWORD conversation)           // 766: on the Messenger tab if 9199's Chat page is there
{
    for (int i = 0; g_ready && i < PAGES; i++)
        if (kPages[i].open == OpenQuickchat && g_there[i] && g_failed[i] < 2) return ShowMessenger9199(user, conversation);
    return ShowMessenger(user, conversation);
}
int DashMessengerSignIn(DWORD user, DWORD on) { return SetMessengerSignIn(user, on); }                  // 549
int DashPasswordSaved(DWORD user, DWORD* on) { return GetPasswordSaved(user, on); }                     // 574
int DashSavePassword(DWORD user, DWORD on) { return SetPasswordSaved(user, on); }                       // 575
int DashSaveLiveId(DWORD user, const WCHAR* mail, const WCHAR* password, void* o) { return SaveLiveId(user, mail, password, o); }        // 572
int DashServiceCall(DWORD app, DWORD message, void* data, void* more) { return MessengerCall(app, message, data, more); }       // 500
int DashServiceStart(DWORD app, DWORD message, DWORD* overlapped, void* data, DWORD size)               // 503
{
    return StartRequest(app, message, overlapped, data, size);
}
int DashPartyInvite(DWORD user, const ULONGLONG* xuids, DWORD count, const WCHAR* text) { return PartyInvite(user, xuids, count, text); }       // 2814
