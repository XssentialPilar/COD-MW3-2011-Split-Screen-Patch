#pragma once
// A cue remains a single engine message. No synthetic events, timestamps
// or edits to the stock localization table. Extended pages encode non-ASCII
// glyphs as two high bytes, never as UTF-8.
namespace languages {
enum Locale : unsigned char { english, spanish, russian, french, german, italian, british,
                              polish, czech, chinese, taiwanese, japanese, korean, thai, unknown };
namespace subtitle {
constexpr unsigned capacity=768;
inline bool space(char c) { return c==' ' || c=='\t'; }
inline bool digit(char c) { return c>='0' && c<='9'; }
inline bool lower(char c) { return c>='a' && c<='z'; }
inline bool upper(char c) { return c>='A' && c<='Z'; }
inline bool terminal(char c) { return c=='?' || c=='!'; }
inline bool frenchGap(char c) { return terminal(c) || c==';' || c==':'; }
inline bool closing(char c) { return c=='.' || c==',' || frenchGap(c) || c==')' || c==']' || c=='%'; }
inline bool opening(char c) { return c=='(' || c=='['; }
inline bool spanishLetter(char c) {
    switch (static_cast<unsigned char>(c)) {
        case 0xc1: case 0xc9: case 0xcd: case 0xd1: case 0xd3: case 0xda: case 0xdc:
        case 0xe1: case 0xe9: case 0xed: case 0xf1: case 0xf3: case 0xfa: case 0xfc:
            return true;
        default: return false;
    }
}
inline bool east(Locale loc) { return loc==chinese || loc==taiwanese || loc==japanese; }
inline bool paired(Locale loc) {
    return east(loc) || loc==korean || loc==thai || loc==russian || loc==polish || loc==czech;
}
inline bool pair(const char* s,Locale loc) {
    return paired(loc) && static_cast<unsigned char>(*s)>=0x81 && static_cast<unsigned char>(s[1])>=0x80;
}
inline unsigned prefix(const char* s) {
    if (s[0]!='^' || s[1]<'1' || s[1]>'6') return 0;
    for (unsigned i=2;i<63 && s[i] && s[i]!='\n';++i)
        if (s[i]=='^') return i;
    return 0;
}

inline bool speaker(const char* s) {
    while (space(*s) || *s=='\n' || *s=='\r') ++s;
    auto end=prefix(s);
    while (end && space(s[end-1])) --end;
    return end && s[end-1]==':';
}

// Split close to the visual middle, favouring a complete phrase. Keep
// the name with speech and French high punctuation with the previous word.
// Long paragraphs, authored line breaks and unspaced runs still use IW5's
// native wrap. Never split a pair, a binding or a format specifier.
inline void balance(char* text, unsigned start,Locale loc) {
    unsigned width=0;
    const unsigned limit=east(loc) ? 46 : 43;
    for (auto* p=text;*p;++p) {
        if (*p=='\n' || *p=='[' || *p=='%' || *p=='&') return;
        if (*p=='^' && digit(p[1])) { ++p; continue; }
        if (pair(p,loc)) { ++p; width+=east(loc) || loc==korean ? 2 : 1; }
        else ++width;
    }
    if (width<=limit || width>limit*2) return;
    unsigned best=0,score=~0u,left=0;
    for (unsigned i=0;text[i];++i) {
        const char c=text[i];
        if (c=='^' && digit(text[i+1])) { ++i; continue; }
        if (pair(text+i,loc)) { ++i; left+=east(loc) || loc==korean ? 2 : 1; continue; }
        if (c==' ' && i>start && left>width/3 && left<width-width/3 &&
            !closing(text[i+1]) && !opening(text[i-1]) && text[i+1]!='^') {
            const auto right=width-left-1;
            unsigned cost=left>right ? left-right : right-left;
            if (!closing(text[i-1])) {
                cost+=6;
                // Avoid stranding a short article or preposition at the
                // right margin when a nearby phrase break is available.
                unsigned j=i;
                while (j>start && lower(text[j-1])) --j;
                if (i-j>0 && i-j<=2 && (j==start || text[j-1]==' ')) cost+=5;
            }
            if (left>limit || right>limit) cost+=12;
            if (cost<score) { score=cost; best=i; }
        }
        ++left;
    }
    if (best) text[best]='\n';
}

// 'false' requests the unchanged input. The original is never truncated.
inline bool format(const char* src,Locale loc,char (&out)[capacity]) {
    if (!src || loc>=unknown) return false;
    while (space(*src) || *src=='\n' || *src=='\r') ++src;
    unsigned n=0;
    const unsigned end=speaker(src) ? prefix(src) : 0;
    if (end) {
        unsigned last=end;
        while (last>2 && space(src[last-1])) --last;
        if (last<=2) return false;
        const bool reset=src[end+1]=='7';
        // Some stock lines end their speaker colour with a bare caret.
        if (!reset && (digit(src[end+1]) || src[last-1]!=':' || !src[end+1])) return false;
        for (unsigned i=0;i<last;++i) out[n++]=src[i];
        out[n++]=' '; out[n++]='^'; out[n++]='7';
        src+=end+(reset ? 2 : 1);
    }
    const unsigned start=n;
    bool gap=false, newline=false, sentenceGap=false;
    unsigned sentence=start;
    for (;*src;++src) {
        if (n+6>=capacity) return false;
        const char c=*src;
        // Leave binding expressions and format tokens opaque to punctuation
        // and case corrections. The engine expands them after localization.
        if ((c=='[' && src[1]=='{') || c=='%' || (c=='&' && src[1]=='&')) {
            const char* stop=src;
            if (c=='[') {
                while (*stop && stop-src<128 && *stop!=']') ++stop;
                if (*stop!=']') return false;
            } else if (c=='&') {
                ++stop;
                while (digit(stop[1])) ++stop;
            } else {
                while (digit(stop[1]) || stop[1]=='.') ++stop;
                if (stop[1]=='s' || stop[1]=='d' || stop[1]=='f' || stop[1]=='i' || stop[1]=='%') ++stop;
            }
            if (gap && n>start) out[n++]=newline ? '\n' : ' ';
            newline=gap=sentenceGap=false;
            if (n+unsigned(stop-src)+2>=capacity) return false;
            while (src<=stop) out[n++]=*src++;
            --src;
            continue;
        }
        if (space(c) || c=='\r' || c=='\n') {
            sentenceGap|=gap;
            gap=true;
            newline|=c=='\n' || c=='\r';
            continue;
        }
        const char prior=n>start ? out[n-1] : 0;
        const bool inverted=loc==spanish && (prior=='\xbf' || prior=='\xa1');
        const bool numeric=digit(prior) && digit(src[1]);
        const bool french=loc==languages::french && frenchGap(c) && !numeric &&
            !frenchGap(prior) && prior!='^';
        // A physical line break is not a new sentence. In particular it
        // must not start a second Spanish question or exclamation.
        const bool fullStop=prior=='.' && n>start+1 && out[n-2]!='.';
        if (prior && !opening(prior) && !inverted &&
            ((gap && !closing(c)) || french ||
             (!gap && (terminal(prior) || prior==',' || prior==';') && (lower(c) || upper(c))))) {
            out[n++]=newline && !closing(c) ? '\n' : ' ';
            if (terminal(prior) || fullStop) sentence=n;
        }
        // Use the original double sentence gap to distinguish a period
        // from an initial or abbreviation. Preserve mixed-case names.
        const bool initial=(n==start || (n==sentence && (terminal(prior) ||
                            (fullStop && sentenceGap))) || (inverted && n==sentence+1)) &&
                           !east(loc) && loc!=thai && loc!=korean &&
                           lower(c) && !upper(src[1]) && !digit(src[1]);
        newline=gap=sentenceGap=false;
        if (pair(src,loc)) { out[n++]=c; out[n++]=*++src; continue; }
        if (c=='^' && digit(src[1])) { out[n++]=c; out[n++]=*++src; continue; }
        if (loc==spanish && terminal(c) && n>sentence && !terminal(prior) &&
            (!src[1] || space(src[1]) || src[1]=='\n' || src[1]=='\r') &&
            (lower(out[sentence]) || upper(out[sentence]) || spanishLetter(out[sentence]))) {
            bool simple=true;
            for (unsigned i=sentence;i<n;++i)
                if (out[i]=='\xbf' || out[i]=='\xa1' || closing(out[i]) || out[i]=='^') simple=false;
            if (simple) {
                for (unsigned i=n;i>sentence;--i) out[i]=out[i-1];
                out[sentence]=c=='?' ? '\xbf' : '\xa1';
                ++n;
            }
        }
        // Standalone English pronoun, including contractions. Do not
        // change aliases, product names, abbreviations or arbitrary casing.
        const bool pronoun=(loc==english || loc==british) && c=='i' &&
            (n==start || out[n-1]==' ' || out[n-1]=='\n') &&
            (!src[1] || space(src[1]) || src[1]=='\'' || closing(src[1]));
        const bool accent=loc==spanish && (n==start || (inverted && n==sentence+1)) &&
                          spanishLetter(c) && static_cast<unsigned char>(c)>=0xe0;
        out[n++]=pronoun || initial || accent ? char(c-'a'+'A') : c;
    }
    if (n<=start) return false;
    out[n]=0;
    balance(out,start,loc);
    return true;
}
}
}
