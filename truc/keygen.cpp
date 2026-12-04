// Keygen Venice ESP - meme algorithme que fn_esp.cpp
#include <windows.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <stdlib.h>

static inline uint32_t ROTR32(uint32_t x, int n) { return (x >> n) | (x << (32 - n)); }

struct Sha256 {
    uint32_t s[8]; uint8_t buf[64]; uint64_t total; size_t blen;
    void init() {
        static const uint32_t iv[8] = { 0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,
                                        0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19 };
        memcpy(s, iv, 32); total = 0; blen = 0;
    }
    void block(const uint8_t* p) {
        static const uint32_t K[64] = {
            0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,
            0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
            0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,
            0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
            0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,
            0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
            0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,
            0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2 };
        uint32_t w[64];
        for (int i = 0; i < 16; i++)
            w[i] = ((uint32_t)p[i * 4] << 24) | ((uint32_t)p[i * 4 + 1] << 16) |
                   ((uint32_t)p[i * 4 + 2] << 8) | (uint32_t)p[i * 4 + 3];
        for (int i = 16; i < 64; i++) {
            uint32_t s0 = ROTR32(w[i - 15], 7) ^ ROTR32(w[i - 15], 18) ^ (w[i - 15] >> 3);
            uint32_t s1 = ROTR32(w[i - 2], 17) ^ ROTR32(w[i - 2], 19) ^ (w[i - 2] >> 10);
            w[i] = w[i - 16] + s0 + w[i - 7] + s1;
        }
        uint32_t a = s[0], b = s[1], c = s[2], d = s[3], e = s[4], f = s[5], g = s[6], h = s[7];
        for (int i = 0; i < 64; i++) {
            uint32_t S1 = ROTR32(e, 6) ^ ROTR32(e, 11) ^ ROTR32(e, 25);
            uint32_t ch = (e & f) ^ (~e & g);
            uint32_t t1 = h + S1 + ch + K[i] + w[i];
            uint32_t S0 = ROTR32(a, 2) ^ ROTR32(a, 13) ^ ROTR32(a, 22);
            uint32_t mj = (a & b) ^ (a & c) ^ (b & c);
            uint32_t t2 = S0 + mj;
            h = g; g = f; f = e; e = d + t1; d = c; c = b; b = a; a = t1 + t2;
        }
        s[0] += a; s[1] += b; s[2] += c; s[3] += d;
        s[4] += e; s[5] += f; s[6] += g; s[7] += h;
    }
    void update(const void* d, size_t n) {
        const uint8_t* p = (const uint8_t*)d; total += n;
        while (n) {
            size_t k = 64 - blen; if (k > n) k = n;
            memcpy(buf + blen, p, k); blen += k; p += k; n -= k;
            if (blen == 64) { block(buf); blen = 0; }
        }
    }
    void final(uint8_t out[32]) {
        uint64_t bits = total * 8; uint8_t z = 0, one = 0x80;
        update(&one, 1); while (blen != 56) update(&z, 1);
        uint8_t lb[8];
        for (int i = 0; i < 8; i++) lb[i] = (uint8_t)(bits >> (56 - i * 8));
        update(lb, 8);
        for (int i = 0; i < 8; i++) {
            out[i * 4] = (uint8_t)(s[i] >> 24); out[i * 4 + 1] = (uint8_t)(s[i] >> 16);
            out[i * 4 + 2] = (uint8_t)(s[i] >> 8); out[i * 4 + 3] = (uint8_t)s[i];
        }
    }
};

static void Hmac(const void* key, size_t kl, const void* d, size_t dl, uint8_t out[32]) {
    uint8_t k[64] = {};
    if (kl > 64) { Sha256 t; t.init(); t.update(key, kl); t.final(k); } else memcpy(k, key, kl);
    uint8_t ip[64], op[64];
    for (int i = 0; i < 64; i++) { ip[i] = k[i] ^ 0x36; op[i] = k[i] ^ 0x5c; }
    Sha256 a; a.init(); a.update(ip, 64); a.update(d, dl);
    uint8_t h[32]; a.final(h);
    Sha256 b; b.init(); b.update(op, 64); b.update(h, 32); b.final(out);
}

static const char* kB32 = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789";
static void B32Enc(const uint8_t* in, int n, char* out) {
    int bits = 0, o = 0; uint32_t acc = 0;
    for (int i = 0; i < n; i++) {
        acc = (acc << 8) | in[i]; bits += 8;
        while (bits >= 5) { bits -= 5; out[o++] = kB32[(acc >> bits) & 31]; }
    }
    if (bits) out[o++] = kB32[(acc << (5 - bits)) & 31];
    out[o] = 0;
}

static const char* kSecret = "v3n1c3-3sp-2026-k3y-s3cr3t-42!";

static uint32_t Fnv32(const void* d, size_t n) {
    const uint8_t* p = (const uint8_t*)d; uint32_t h = 0x811C9DC5u;
    for (size_t i = 0; i < n; i++) { h ^= p[i]; h *= 0x01000193u; }
    return h;
}

static uint32_t LocalHwid() {
    char src[512] = {}; size_t n = 0;
    wchar_t guid[128] = {}; DWORD sz = sizeof(guid) - 2;
    if (RegGetValueW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Cryptography", L"MachineGuid",
                     RRF_RT_REG_SZ, nullptr, guid, &sz) == ERROR_SUCCESS) {
        char a[128] = {};
        WideCharToMultiByte(CP_ACP, 0, guid, -1, a, sizeof(a) - 1, nullptr, nullptr);
        size_t l = strlen(a); memcpy(src + n, a, l); n += l;
    }
    DWORD vs = 0;
    if (GetVolumeInformationW(L"C:\\", nullptr, 0, &vs, nullptr, nullptr, nullptr, 0)) {
        memcpy(src + n, &vs, 4); n += 4;
    }
    char host[64] = {}; DWORD hl = sizeof(host) - 1;
    if (GetComputerNameA(host, &hl)) { memcpy(src + n, host, hl); n += hl; }
    if (!n) { strcpy(src, "fallback"); n = 8; }
    return Fnv32(src, n);
}

int main(int argc, char** argv) {
    SetConsoleOutputCP(65001);
    if (argc >= 2 && !_stricmp(argv[1], "--hwid")) {
        printf("HWID de cette machine : %08X\n", LocalHwid());
        return 0;
    }
    int days = 30, tier = 1, count = 1;
    unsigned hw = 0;

    if (argc >= 2) days = atoi(argv[1]);
    if (argc >= 3) tier = atoi(argv[2]);
    if (argc >= 4) hw = (unsigned)strtoul(argv[3], nullptr, 16);
    if (argc >= 5) count = atoi(argv[4]);
    if (count < 1) count = 1;
    if (count > 200) count = 200;
    if (tier < 1) tier = 1;
    if (tier > 3) tier = 3;

    printf("\n  VENICE ESP - keygen\n  jours=%d (0 = illimite)  tier=%d  hwid=%s  nombre=%d\n\n",
           days, tier, hw ? argv[3] : "libre", count);

    uint16_t d = (days <= 0) ? 0xFFFF : (uint16_t)days;
    for (int i = 0; i < count; i++) {
        uint8_t bin[12] = {};
        bin[0] = 1; bin[1] = (uint8_t)tier;
        memcpy(bin + 2, &d, 2);
        memcpy(bin + 4, &hw, 4);
        uint8_t mac[32];
        Hmac(kSecret, strlen(kSecret), bin, 8, mac);
        memcpy(bin + 8, mac, 4);
        char b[32]; B32Enc(bin, 12, b);
        printf("  VEN-%.5s-%.5s-%.5s-%.5s\n", b, b + 5, b + 10, b + 15);
    }
    printf("\n  Rappel : hwid 0 = cle universelle (non liee).\n");
    return 0;
}