// unity.xex: name and picture of a homebrew program from xboxunity.net, which only talks TLS 1.2. In memory only while something is looked up
#pragma once
#define UNITY_VERSION 1
#define UNITY_ICON    0x4000                // room for a picture
struct UnityHost {
    DWORD version;
    void* (__cdecl* alloc)(size_t);
    void (__cdecl* free)(void*);
    int (*open)(const char* host, int port);            // a socket, -1: not to be reached
    int (*read)(int socket, void* to, int size);        // as recv and send
    int (*write)(int socket, const void* from, int size);
    void (*close)(int socket);
    void (*random)(void* to, DWORD size);
};
struct UnityHit { DWORD id, iconLength; WCHAR name[64]; };          // id: the site's number for it
enum { UNITY_NONE, UNITY_FOUND, UNITY_BUSY };           // BUSY: or not to be reached; another time
// name: of its folder or file, UTF-8 or Latin-1. title: its own title id, 0: none. icon: UNITY_ICON bytes
typedef int (*UnityFn)(const UnityHost* host, const char* name, DWORD title, UnityHit* hit, BYTE* icon);
