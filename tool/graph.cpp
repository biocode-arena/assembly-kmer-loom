#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <string>
#include <utility>
#include <vector>

using U128 = unsigned __int128;

static inline uint64_t mix64(uint64_t x) {
    x += 0x9e3779b97f4a7c15ULL;
    x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ULL;
    x = (x ^ (x >> 27)) * 0x94d049bb133111ebULL;
    return x ^ (x >> 31);
}
static inline uint64_t hash128(U128 x) {
    return mix64((uint64_t)x ^ (uint64_t)(x >> 64));
}

struct KmerTable {
    std::vector<uint64_t> lo;
    std::vector<uint16_t> count;
    size_t mask = 0, used = 0;

    explicit KmerTable(size_t initial = (1u << 20)) { reset(initial); }
    void reset(size_t cap) {
        lo.assign(cap, 0); count.assign(cap, 0);
        mask = cap - 1; used = 0;
    }
    static inline U128 stored(U128 x) { return x + (U128)1; }
    void grow() {
        std::vector<uint64_t> oldlo(std::move(lo));
        std::vector<uint16_t> oldc(std::move(count));
        size_t oldcap = mask + 1, cap = oldcap << 1;
        lo.assign(cap, 0); count.assign(cap, 0);
        mask = cap - 1; used = 0;
        for (size_t i = 0; i < oldcap; ++i) if (oldlo[i]) {
            put_count((U128)oldlo[i] - (U128)1, oldc[i]);
        }
    }
    void put_count(U128 x, uint16_t n) {
        U128 y = stored(x);
        uint64_t a = (uint64_t)y;
        size_t p = hash128(y) & mask;
        while (lo[p]) {
            if (lo[p] == a) {
                uint32_t z = (uint32_t)count[p] + n;
                count[p] = (uint16_t)std::min<uint32_t>(65535, z);
                return;
            }
            p = (p + 1) & mask;
        }
        lo[p] = a; count[p] = n; ++used;
    }
    inline void add(U128 x) {
        if (used * 10 >= (mask + 1) * 7) grow();
        U128 y = stored(x);
        uint64_t a = (uint64_t)y;
        size_t p = hash128(y) & mask;
        while (lo[p]) {
            if (lo[p] == a) {
                if (count[p] != 65535) ++count[p];
                return;
            }
            p = (p + 1) & mask;
        }
        lo[p] = a; count[p] = 1; ++used;
    }
    inline uint16_t get(U128 x) const {
        U128 y = stored(x);
        uint64_t a = (uint64_t)y;
        size_t p = hash128(y) & mask;
        while (lo[p]) {
            if (lo[p] == a) return count[p];
            p = (p + 1) & mask;
        }
        return 0;
    }
    template<class F> void each(F f) const {
        for (size_t i = 0; i <= mask; ++i)
            if (lo[i]) f((U128)lo[i] - (U128)1, count[i]);
    }
};

static constexpr int K = 31;
static constexpr int BITS = 2 * K;
static const U128 MASK = ((U128)1 << BITS) - 1;

static inline uint64_t reverse_bits64(uint64_t x) {
    x = ((x & 0x5555555555555555ULL) << 1) | ((x >> 1) & 0x5555555555555555ULL);
    x = ((x & 0x3333333333333333ULL) << 2) | ((x >> 2) & 0x3333333333333333ULL);
    x = ((x & 0x0f0f0f0f0f0f0f0fULL) << 4) | ((x >> 4) & 0x0f0f0f0f0f0f0f0fULL);
    return __builtin_bswap64(x);
}
static inline U128 reverse_complement(U128 x) {
    uint64_t lo=(uint64_t)x, hi=(uint64_t)(x>>64);
    U128 y=((U128)reverse_bits64(lo)<<64) | reverse_bits64(hi);
    uint64_t a=(uint64_t)y, b=(uint64_t)(y>>64);
    a=((a&0x5555555555555555ULL)<<1)|((a>>1)&0x5555555555555555ULL);
    b=((b&0x5555555555555555ULL)<<1)|((b>>1)&0x5555555555555555ULL);
    y=((U128)b<<64)|a;
    return (y >> (128-BITS)) ^ MASK;
}
static inline U128 canon(U128 x) {
    U128 r = reverse_complement(x);
    return x < r ? x : r;
}
static inline int base(char c) {
    switch (c) {
        case 'A': case 'a': return 0;
        case 'C': case 'c': return 1;
        case 'G': case 'g': return 2;
        case 'T': case 't': return 3;
        default: return -1;
    }
}

static std::string quote_shell(const std::string &s) {
    std::string q="'";
    for (char c:s) { if (c=='\'') q += "'\\''"; else q += c; }
    return q+"'";
}
static void count_file(const std::string &path, KmerTable &tab) {
    bool compressed = path.size() >= 3 && path.substr(path.size()-3) == ".gz";
    std::string cmd = (compressed ? "gzip -cd -- " : "cat -- ") + quote_shell(path);
    FILE *f = popen(cmd.c_str(), "r");
    if (!f) { std::cerr << "cannot open " << path << "\n"; return; }
    char line[1 << 16];
    while (fgets(line, sizeof(line), f)) {
        if (line[0] != '@') continue;
        if (!fgets(line, sizeof(line), f)) break;
        U128 fw = 0, rv = 0; int run = 0;
        for (char *p = line; *p && *p != '\n' && *p != '\r'; ++p) {
            int b = base(*p);
            if (b < 0) { fw = rv = 0; run = 0; continue; }
            fw = ((fw << 2) | (U128)b) & MASK;
            rv = (rv >> 2) | ((U128)(3 - b) << (BITS - 2));
            if (++run >= K) tab.add(fw < rv ? fw : rv);
        }
        if (!fgets(line, sizeof(line), f)) break;
        if (!fgets(line, sizeof(line), f)) break;
    }
    pclose(f);
}

static std::vector<std::string> read_illumina_files(const std::string &manifest) {
    std::ifstream in(manifest);
    std::string line;
    std::getline(in, line);
    std::string::size_type slash = manifest.find_last_of('/');
    std::string dir = slash == std::string::npos ? "." : manifest.substr(0, slash);
    std::vector<std::string> out;
    while (std::getline(in, line)) {
        if (line.empty()) continue;
        std::vector<std::string> f;
        size_t a = 0;
        for (;;) {
            size_t b = line.find('\t', a);
            f.push_back(line.substr(a, b == std::string::npos ? b : b-a));
            if (b == std::string::npos) break;
            a = b + 1;
        }
        if (f.size() < 3 || f[1] != "illumina") continue;
        size_t p = 0;
        while (p <= f[2].size()) {
            size_t q = f[2].find(',', p);
            std::string x = f[2].substr(p, q == std::string::npos ? q : q-p);
            if (!x.empty()) out.push_back((x[0] == '/') ? x : dir + "/" + x);
            if (q == std::string::npos) break;
            p = q + 1;
        }
        break;
    }
    return out;
}

struct Neighbors {
    U128 key[4];
    int b[4];
    int n = 0;
};
static inline void add_neighbor(Neighbors &z, U128 key, int b) {
    for (int i = 0; i < z.n; ++i) if (z.key[i] == key) return;
    z.key[z.n] = key; z.b[z.n] = b; ++z.n;
}
static Neighbors right_neighbors(U128 code, const KmerTable &tab, int cutoff) {
    Neighbors z;
    for (int b = 0; b < 4; ++b) {
        U128 ncode = ((code << 2) | (U128)b) & MASK;
        U128 nkey = canon(ncode);
        if (tab.get(nkey) >= cutoff) add_neighbor(z, nkey, b);
    }
    return z;
}
static Neighbors left_neighbors(U128 code, const KmerTable &tab, int cutoff) {
    Neighbors z;
    for (int b = 0; b < 4; ++b) {
        U128 ncode = (code >> 2) | ((U128)b << (BITS - 2));
        U128 nkey = canon(ncode);
        if (tab.get(nkey) >= cutoff) add_neighbor(z, nkey, b);
    }
    return z;
}
static std::string decode(U128 x) {
    static const char dna[] = "ACGT";
    std::string s(K, 'A');
    for (int i = K-1; i >= 0; --i) { s[i] = dna[(unsigned)(x & 3)]; x >>= 2; }
    return s;
}
static inline U128 append_code(U128 code, int b) {
    return ((code << 2) | (U128)b) & MASK;
}

struct Assembly {
    const KmerTable &tab;
    int cutoff;
    std::vector<uint8_t> used;
    std::vector<std::string> seqs;
    Assembly(const KmerTable &t, int c) : tab(t), cutoff(c) {
        used.assign(tab.mask + 1, 0);
    }
    bool was_used(U128 key) const {
        U128 y = KmerTable::stored(key);
        size_t p = hash128(y) & tab.mask;
        uint64_t a=(uint64_t)y;
        while (tab.lo[p]) {
            if (tab.lo[p]==a) return used[p];
            p=(p+1)&tab.mask;
        }
        return true;
    }
    void mark(U128 key) {
        U128 y = KmerTable::stored(key);
        size_t p = hash128(y) & tab.mask;
        uint64_t a=(uint64_t)y;
        while (tab.lo[p]) {
            if (tab.lo[p]==a) { used[p]=1; return; }
            p=(p+1)&tab.mask;
        }
    }
    void walk(U128 start, int first_index) {
        Neighbors first = right_neighbors(start, tab, cutoff);
        if (first_index >= first.n) return;
        U128 code = start;
        std::string s = decode(code);
        int edge = first_index;
        size_t guard = 0;
        for (;;) {
            Neighbors rn = right_neighbors(code, tab, cutoff);
            if (edge >= rn.n) break;
            int b = rn.b[edge];
            U128 next_code = append_code(code, b);
            U128 next_key = canon(next_code);
            Neighbors nl = left_neighbors(next_code, tab, cutoff);
            Neighbors nr = right_neighbors(next_code, tab, cutoff);
            if (nl.n == 1 && nr.n == 1 && was_used(next_key)) return;
            code = next_code;
            s.push_back("ACGT"[b]);
            ++guard;
            Neighbors l2 = nl;
            Neighbors r2 = nr;
            if (l2.n == 1 && r2.n == 1) {
                mark(next_key); edge = 0;
            } else break;
            if (guard > tab.used + 2) break;
        }
        if (s.size() >= 500) seqs.push_back(std::move(s));
    }
    void circular(U128 start) {
        if (was_used(canon(start))) return;
        std::string s = decode(start);
        U128 code = start;
        mark(canon(code));
        for (size_t guard=0; guard <= tab.used+2; ++guard) {
            Neighbors r=right_neighbors(code,tab,cutoff);
            if (r.n != 1) break;
            code=append_code(code,r.b[0]);
            if (code==start) break;
            s.push_back("ACGT"[r.b[0]]);
            U128 k=canon(code);
            if (was_used(k)) break;
            mark(k);
        }
        if (s.size()>=500) seqs.push_back(std::move(s));
    }
    void run() {
        tab.each([&](U128 key, uint16_t) {
            if (was_used(key)) return;
            U128 rc=reverse_complement(key);
            for (int pass=0; pass<2; ++pass) {
                U128 o=pass ? rc : key;
                Neighbors l=left_neighbors(o,tab,cutoff), r=right_neighbors(o,tab,cutoff);
                if (l.n==1 && r.n==1) continue;
                for (int i=0;i<r.n;++i) walk(o,i);
            }
        });
        tab.each([&](U128 key, uint16_t) {
            if (was_used(key)) return;
            Neighbors l=left_neighbors(key,tab,cutoff), r=right_neighbors(key,tab,cutoff);
            if (l.n==1 && r.n==1) circular(key);
        });
    }
};

int main(int argc, char **argv) {
    if (argc < 4) { std::cerr << "usage: graph manifest.tsv output.fa threads\n"; return 2; }
    std::vector<std::string> files=read_illumina_files(argv[1]);
    if (files.empty()) { std::cerr << "manifest has no illumina sample\n"; return 3; }
    (void)std::atoi(argv[3]);
    KmerTable table;
    for (const auto &f: files) {
        count_file(f, table);
        std::cerr << "after file distinct k-mers " << table.used << "\n";
    }
    std::cerr << "distinct k-mers " << table.used << "\n";
    int cutoff=3;
    size_t n1=0,n2=0,solid_n=0;
    table.each([&](U128, uint16_t c){
        if(c==1)++n1; else if(c==2)++n2;
        if(c>=cutoff) ++solid_n;
    });
    if (n1 > table.used*7/10 && n2 > n1/20) cutoff=4;
    // Re-evaluate solid_n if the abundance-aware rule raised the threshold.
    if (cutoff==4) {
        solid_n=0;
        table.each([&](U128, uint16_t c){if(c>=cutoff) ++solid_n;});
    }
    std::cerr << "singletons " << n1 << " doubles " << n2
              << " solid " << solid_n << " cutoff " << cutoff << "\n";
    size_t cap=1u<<20;
    while (cap < (solid_n*10)/6 + 16) cap <<= 1;
    KmerTable compact(cap);
    table.each([&](U128 k,uint16_t c){if(c>=cutoff) compact.put_count(k,c);});
    size_t compact_mask=compact.mask, compact_used=compact.used;
    table = std::move(compact);
    table.mask=compact_mask;
    table.used=compact_used;
    std::cerr << "graph nodes " << table.used << "\n";
    Assembly a(table,1); a.run();
    std::sort(a.seqs.begin(),a.seqs.end(),[](const std::string&x,const std::string&y){return x.size()>y.size();});
    std::ofstream out(argv[2]);
    if (!out) { std::cerr << "cannot write output\n"; return 4; }
    size_t id=0;
    for (const auto &s:a.seqs) {
        if (s.size()<500) continue;
        out << ">contig_" << (++id) << " length=" << s.size() << "\n";
        for (size_t p=0;p<s.size();p+=80) out << s.substr(p,std::min<size_t>(80,s.size()-p)) << '\n';
    }
    std::cerr << "contigs " << id << "\n";
    return id ? 0 : 5;
}
