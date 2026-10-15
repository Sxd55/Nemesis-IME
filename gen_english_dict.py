# -*- coding: utf-8 -*-
"""
gen_english_dict.py
生成超高覆盖率（33,000+常用现代英语词汇及形态）、零拼音污染的权威英文词库 EnglishDict.h
"""
import os
import urllib.request

cache_dir = os.path.dirname(os.path.abspath(__file__))
path_20k = os.path.join(cache_dir, "_cache_20k.txt")
path_scrabble = os.path.join(cache_dir, "_cache_scrabble.txt")

# 1. 获取 Google 20k 现代核心高频词表
words_20k = set()
if os.path.exists(path_20k) and os.path.getsize(path_20k) > 10000:
    with open(path_20k, "r", encoding="utf-8") as f:
        words_20k = set(w.strip().lower() for w in f if w.strip())
else:
    try:
        url_20k = "https://raw.githubusercontent.com/first20hours/google-10000-english/master/20k.txt"
        print("Downloading 20k.txt...")
        data = urllib.request.urlopen(url_20k, timeout=10).read().decode("utf-8")
        with open(path_20k, "w", encoding="utf-8") as f:
            f.write(data)
        words_20k = set(w.strip().lower() for w in data.splitlines() if w.strip())
    except Exception as e:
        print("Warning: failed to download 20k.txt:", e)

# 2. 获取 Scrabble 官方词典（用于智能提取 20k 核心词的复数、过去式、进行时、副词等派生词）
scrabble_words = set()
if os.path.exists(path_scrabble) and os.path.getsize(path_scrabble) > 100000:
    with open(path_scrabble, "r", encoding="utf-8") as f:
        scrabble_words = set(w.strip().lower() for w in f if w.strip())
else:
    try:
        url_scrabble = "https://raw.githubusercontent.com/redbo/scrabble/master/dictionary.txt"
        print("Downloading dictionary.txt...")
        data = urllib.request.urlopen(url_scrabble, timeout=10).read().decode("utf-8")
        with open(path_scrabble, "w", encoding="utf-8") as f:
            f.write(data)
        scrabble_words = set(w.strip().lower() for w in data.splitlines() if w.strip())
    except Exception as e:
        print("Warning: failed to download dictionary.txt:", e)

# 扩展 20k 词汇的常见标准形态
expanded = set(words_20k)
if scrabble_words:
    for w in words_20k:
        for suffix in ['s', 'es', 'd', 'ed', 'ing', 'ly', 'er', 'est', 'r', 'y']:
            inflected = w + suffix
            if inflected in scrabble_words:
                expanded.add(inflected)
            if w.endswith('e'):
                inflected2 = w[:-1] + suffix
                if inflected2 in scrabble_words:
                    expanded.add(inflected2)

# 3. 补充计算机、AI、现代开发高频技术词汇
tech_words = [
    "admin", "algorithm", "android", "api", "app", "apple", "async", "auth", "auto",
    "backend", "backup", "base", "batch", "bin", "blog", "boolean", "boot", "branch",
    "browser", "buffer", "bug", "build", "byte", "cache", "call", "card", "case", "catch",
    "center", "cert", "channel", "chart", "chat", "chatgpt", "check", "chrome", "class",
    "client", "clone", "cloud", "cluster", "code", "commit", "config", "connect", "const",
    "cookie", "core", "cpu", "cron", "css", "daemon", "data", "database", "date", "debug",
    "deepseek", "default", "delete", "deploy", "dest", "dev", "diff", "dir", "disk", "div",
    "dll", "dns", "docker", "doc", "docs", "domain", "download", "driver", "dump", "edge",
    "edit", "editor", "element", "email", "encode", "env", "error", "eval", "event", "excel",
    "exec", "exit", "export", "fail", "false", "fast", "feature", "fetch", "field", "file",
    "filter", "find", "fix", "flag", "flow", "font", "format", "frame", "free", "frontend",
    "func", "function", "game", "gateway", "get", "git", "github", "gitlab", "global", "google",
    "gpu", "gradient", "graph", "group", "guide", "handle", "hash", "header", "heap", "hello",
    "help", "hook", "host", "html", "http", "https", "icon", "id", "image", "import", "index",
    "info", "init", "input", "install", "int", "interface", "ip", "item", "java", "javascript",
    "join", "json", "key", "kill", "layer", "layout", "learn", "lib", "limit", "line", "link",
    "linux", "list", "load", "local", "log", "login", "logout", "loop", "main", "malloc", "map",
    "match", "max", "memory", "menu", "message", "meta", "method", "min", "mini", "mobile",
    "mock", "mode", "model", "module", "msg", "mutex", "name", "native", "net", "network",
    "new", "next", "node", "null", "num", "oauth", "obj", "object", "ok", "online", "open",
    "openai", "option", "order", "output", "package", "page", "panel", "param", "parse", "pass",
    "password", "path", "peer", "perf", "permission", "pid", "ping", "pipe", "pkg", "plugin",
    "point", "pool", "port", "post", "prev", "print", "private", "process", "prod", "profile",
    "project", "prompt", "prop", "proto", "protocol", "proxy", "public", "push", "python",
    "query", "queue", "quit", "ram", "random", "range", "raw", "react", "read", "record",
    "redis", "ref", "regex", "release", "reload", "remote", "remove", "render", "req", "request",
    "res", "reset", "resolve", "resource", "response", "restart", "result", "resume", "return",
    "root", "route", "router", "row", "run", "rust", "save", "scale", "scan", "schema", "scope",
    "script", "scroll", "search", "sec", "secret", "select", "self", "send", "sender", "server",
    "session", "set", "setting", "setup", "share", "shell", "show", "size", "skill", "skip",
    "sleep", "socket", "span", "spawn", "speed", "sql", "src", "ssl", "stack", "stage",
    "standard", "start", "stat", "state", "static", "status", "std", "step", "stop", "storage",
    "str", "stream", "string", "struct", "style", "sub", "submit", "sudo", "summary", "super",
    "switch", "sync", "system", "tab", "table", "tag", "tar", "target", "task", "tcp", "team",
    "temp", "term", "terminal", "test", "text", "thread", "time", "timeout", "timer", "timestamp",
    "title", "tmp", "todo", "token", "tool", "top", "total", "trace", "track", "trans", "true",
    "type", "udp", "ui", "undefined", "undo", "unit", "unix", "unknown", "unlink", "unlock",
    "update", "upgrade", "upload", "uri", "url", "usage", "usb", "user", "util", "val", "valid",
    "validate", "value", "var", "variable", "version", "video", "view", "vip", "virtual", "vm",
    "void", "wait", "warn", "warning", "watch", "web", "weight", "wifi", "win", "window",
    "windows", "word", "work", "worker", "workspace", "wrap", "write", "ws", "www", "xml",
    "yaml", "year", "yield", "zip", "zone",
    # 核心新增科技、项目及词库
    "savage", "antigravity", "pytorch", "torch", "autograd", "cuda", "matmul", "tokenizer",
    "transformer", "attention", "embedding", "embeddings", "quantization", "diffusion",
    "gemini", "claude", "qwen", "llama", "mistral", "huggingface", "cursor", "copilot",
    "vscode", "vllm", "ollama", "numpy", "scipy", "pandas", "matplotlib", "flask", "fastapi",
    "django", "vue", "vite", "webpack", "tailwind", "sass", "less", "npm", "yarn", "pnpm",
    "pip", "cargo", "golang", "rustc", "llvm", "clang", "msvc", "cmake", "ninja",
    "vibe", "vivid", "vlog", "vlogger", "devops", "kubernetes", "k8s"
]
for w in tech_words:
    expanded.add(w.lower())

# 4. 纯中文拼音音节定义
pinyin_syls = set([
    'a','ai','an','ang','ao','ba','bai','ban','bang','bao','bei','ben','beng','bi','bian','biao','bie','bin','bing','bo','bu',
    'ca','cai','can','cang','cao','ce','cen','ceng','cha','chai','chan','chang','chao','che','chen','cheng','chi','chong','chou','chu','chua','chuai','chuan','chuang','chui','chun','chuo','ci','cong','cou','cu','cuan','cui','cun','cuo',
    'da','dai','dan','dang','dao','de','dei','den','deng','di','dia','dian','diao','die','ding','diu','dong','dou','du','duan','dui','dun','duo',
    'e','ei','en','eng','er',
    'fa','fan','fang','fei','fen','feng','fiao','fo','fou','fu',
    'ga','gai','gan','gang','gao','ge','gei','gen','geng','gong','gou','gu','gua','guai','guan','guang','gui','gun','guo',
    'ha','hai','han','hang','hao','he','hei','hen','heng','hong','hou','hu','hua','huai','huan','huang','hui','hun','huo',
    'ji','jia','jian','jiang','jiao','jie','jin','jing','jiong','jiu','ju','juan','jue','jun',
    'ka','kai','kan','kang','kao','ke','kei','ken','keng','kong','kou','ku','kua','kuai','kuan','kuang','kui','kun','kuo',
    'la','lai','lan','lang','lao','le','lei','leng','li','lia','lian','liang','liao','lie','lin','ling','liu','lo','long','lou','lu','luan','lue','lun','luo','lv','lve',
    'ma','mai','man','mang','mao','me','mei','men','meng','mi','mian','miao','mie','min','ming','miu','mo','mou','mu',
    'na','nai','nan','nang','nao','ne','nei','nen','neng','ni','nian','niang','niao','nie','nin','ning','niu','nong','nou','nu','nuan','nue','nun','nuo','nv','nve',
    'o','ou',
    'pa','pai','pan','pang','pao','pei','pen','peng','pi','pian','piao','pie','pin','ping','po','pou','pu',
    'qi','qia','qian','qiang','qiao','qie','qin','qing','qiong','qiu','qu','quan','que','qun',
    'ran','rang','rao','re','ren','reng','ri','rong','rou','ru','rua','ruan','rui','run','ruo',
    'sa','sai','san','sang','sao','se','sen','seng','sha','shai','shan','shang','shao','she','shei','shen','sheng','shi','shou','shu','shua','shuai','shuan','shuang','shui','shun','shuo','si','song','sou','su','suan','sui','sun','suo',
    'ta','tai','tan','tang','tao','te','tei','teng','ti','tian','tiao','tie','ting','tong','tou','tu','tuan','tui','tun','tuo',
    'wa','wai','wan','wang','wei','wen','weng','wo','wu',
    'xi','xia','xian','xiang','xiao','xie','xin','xing','xiong','xiu','xu','xuan','xue','xun',
    'ya','yan','yang','yao','ye','yi','yin','ying','yo','yong','you','yu','yuan','yue','yun',
    'za','zai','zan','zang','zao','ze','zei','zen','zeng','zha','zhai','zhan','zhang','zhao','zhe','zhei','zhen','zheng','zhi','zhong','zhou','zhu','zhua','zhuai','zhuan','zhuang','zhui','zhun','zhuo','zi','zong','zou','zu','zuan','zui','zun','zuo'
])

# 英文与拼音重合但确属高频常用真实英文单词（必须保留，双重命中时中文排首位，英文排次位）
genuine_english_overlap = set([
    'a', 'an', 'and', 'as', 'at', 'am', 'be', 'by', 'do', 'go', 'he', 'if', 'in', 'is', 'it', 'me', 'my', 'no', 'of', 'on', 'or', 'so', 'to', 'up', 'us', 'we',
    'can', 'fan', 'man', 'men', 'pan', 'pin', 'run', 'sun', 'die', 'tie', 'pie', 'gun', 'pen', 'ran', 'tan', 'bin', 'den', 'lie',
    'long', 'song', 'hang', 'bang', 'gang', 'ping', 'ding', 'ring', 'king', 'wing', 'sing',
    'you', 'she', 'see', 'due', 'area', 'page', 'one', 'time', 'site', 'here', 'like', 'date', 'name', 'data', 'make', 'made', 'line', 'take', 'case', 'same', 'house', 'game', 'care', 'media', 'size', 'guide', 'change', 'sale', 'human', 'mobile', 'side', 'quote', 'range', 'release', 'future', 'share', 'sure', 'base', 'nature', 'mean', 'seen', 'menu', 'silver', 'came', 'huge', 'machine', 'nice', 'mode', 'late', 'police'
])

# 纯中文地名/拼音全称过滤（防止打 beijing 出现 beijing 英文候选）
chinese_places = set([
    'beijing', 'shanghai', 'shenzhen', 'guangzhou', 'tianjin', 'taiwan', 'hongkong', 'nanjing', 'wuhan', 'chengdu', 'hangzhou', 'chongqing', 'xian', 'china'
])

# 5. 精确过滤：剔除纯拼音音节伪词和中文地名，杜绝拼音倒灌污染
final_words = []
for w in expanded:
    w = w.strip().lower()
    if not w or len(w) < 1:
        continue
    # 只收录纯小写英文字母
    if not all('a' <= c <= 'z' for c in w):
        continue
    if w in chinese_places:
        continue
    if w in pinyin_syls and w not in genuine_english_overlap:
        continue
    final_words.append(w)

final_words = sorted(list(set(final_words)))
print(f"Final clean English word count: {len(final_words)}")

# 6. 生成 EnglishDict.h
out_path = os.path.join(cache_dir, "EnglishDict.h")
with open(out_path, "w", encoding="utf-8") as f:
    f.write("#pragma once\n")
    f.write("// 自动生成的高频现代英语词库与微软拼音对齐英文候选引擎\n")
    f.write("// 生成词汇数: {}\n\n".format(len(final_words)))
    f.write("#include <string>\n")
    f.write("#include <vector>\n")
    f.write("#include <algorithm>\n")
    f.write("#include <cwctype>\n\n")
    f.write("namespace py {\n\n")
    f.write("struct EnglishCand {\n")
    f.write("    std::wstring word;\n")
    f.write("    int tier;        // 0: 精确匹配置顶, 1: 前缀推荐, 2: 中英重合候选\n")
    f.write("    long long score; // 排序权重得分\n")
    f.write("    std::string py;  // 原始输入串\n")
    f.write("};\n\n")
    
    f.write(f"static const size_t kEnglishWordCount = {len(final_words)};\n")
    f.write("static const char* const kEnglishWords[] = {\n")
    for w in final_words:
        f.write(f'    "{w}",\n')
    f.write("};\n\n")
    
    f.write("""static inline std::wstring ToLowerW(const std::string& s) {
    std::wstring w;
    for (char c : s) w += (wchar_t)tolower((unsigned char)c);
    return w;
}

static inline std::wstring ToCapitalW(const std::string& s) {
    std::wstring w;
    for (size_t i = 0; i < s.size(); ++i) {
        if (i == 0) w += (wchar_t)toupper((unsigned char)s[i]);
        else w += (wchar_t)tolower((unsigned char)s[i]);
    }
    return w;
}

static inline std::wstring ToUpperW(const std::string& s) {
    std::wstring w;
    for (char c : s) w += (wchar_t)toupper((unsigned char)c);
    return w;
}

// 检查是否全为英文字母
static inline bool IsPureAlpha(const std::string& s) {
    if (s.empty()) return false;
    for (char c : s) {
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'))) return false;
    }
    return true;
}

// 检查输入是否包含汉语拼音中不可能出现的字母组合（如包含非 l/n/j/q/x 后的字母 v）
static inline bool HasNonPinyinV(const std::string& s) {
    for (size_t i = 0; i < s.size(); ++i) {
        char c = (char)tolower((unsigned char)s[i]);
        if (c == 'v') {
            if (i == 0) return true;
            char prev = (char)tolower((unsigned char)s[i - 1]);
            if (prev != 'l' && prev != 'n' && prev != 'j' && prev != 'q' && prev != 'x') {
                return true;
            }
        }
    }
    return false;
}

// 在词表中二分查找是否为完整英文单词
static inline bool IsExactEnglishWord(const std::string& s) {
    std::string low;
    for (char c : s) low += (char)tolower((unsigned char)c);
    auto it = std::lower_bound(kEnglishWords, kEnglishWords + kEnglishWordCount, low,
                               [](const char* a, const std::string& b) {
                                   return std::string(a) < b;
                               });
    return (it != kEnglishWords + kEnglishWordCount && low == *it);
}

// 智能获取英文候选列表（完全对齐微软拼音打英文出候选词体验）
// raw: 用户当前键入的字母串（如 "savage", "hello", "can", "gith"）
// hasStrongChinese: 当前中文拼音解析是否命中了无损合法中文词（如 can -> 餐, women -> 我们）
inline std::vector<EnglishCand> GetEnglishCandidates(const std::string& raw, bool hasStrongChinese) {
    std::vector<EnglishCand> out;
    if (!IsPureAlpha(raw) || raw.size() < 2) return out;

    std::string low;
    for (char c : raw) low += (char)tolower((unsigned char)c);

    bool exact = IsExactEnglishWord(low);
    bool nonPinyinV = HasNonPinyinV(low);

    std::wstring wLow = ToLowerW(low);
    std::wstring wCap = ToCapitalW(low);
    std::wstring wUp = ToUpperW(low);

    bool isCapitalInput = (raw.size() >= 1 && raw[0] >= 'A' && raw[0] <= 'Z');
    bool isAllUpper = true;
    for (char c : raw) if (c < 'A' || c > 'Z') { isAllUpper = false; break; }

    std::wstring firstWord = wLow;
    std::wstring secondWord = wCap;
    if (isAllUpper && raw.size() <= 8) {
        firstWord = wUp;
        secondWord = wCap;
    } else if (isCapitalInput) {
        firstWord = wCap;
        secondWord = wLow;
    }

    if (exact || nonPinyinV) {
        EnglishCand c1; c1.word = firstWord; c1.tier = 0; c1.score = 6500000LL; c1.py = low; out.push_back(c1);
        if (secondWord != firstWord) {
            EnglishCand c2; c2.word = secondWord; c2.tier = 0; c2.score = 6490000LL; c2.py = low; out.push_back(c2);
        }
        if (low.size() <= 5 && wUp != firstWord && wUp != secondWord) {
            EnglishCand c3; c3.word = wUp; c3.tier = 0; c3.score = 6480000LL; c3.py = low; out.push_back(c3);
        }
    } else {
        // 前缀联想匹配（如用户输入了 gith, windo, pyth, sava -> 联想真实词 github, windows, python, savage）
        auto it = std::lower_bound(kEnglishWords, kEnglishWords + kEnglishWordCount, low,
                                   [](const char* a, const std::string& b) {
                                       return std::string(a) < b;
                                   });
        int count = 0;
        while (it != kEnglishWords + kEnglishWordCount && count < 2) {
            std::string candidate(*it);
            if (candidate.size() > low.size() && candidate.compare(0, low.size(), low) == 0) {
                EnglishCand ec;
                ec.word = isCapitalInput ? ToCapitalW(candidate) : ToLowerW(candidate);
                ec.tier = hasStrongChinese ? 2 : 1;
                ec.score = 4200000LL - (long long)count * 10000LL;
                ec.py = candidate;
                out.push_back(ec);
                count++;
            } else {
                break;
            }
            ++it;
        }
    }

    return out;
}

} // namespace py
""")

print("EnglishDict.h generated successfully!")
