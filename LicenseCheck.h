// LicenseCheck.h - 一机一码授权 L2（TIP 侧）：读 license.dat → Windows CNG 验签 → 机器码（四源取三）→ 试用计时
// 口径与 license_lib.py（助手侧）严格一致：同一文件、同一算法、同一机器码编码，两边结果必须一致。
// 只读不改：不做任何写入授权文件的操作；结果缓存 5 分钟；**永不阻断打字**（降级只锁润色/CSC，由助手侧执行）。
#pragma once
#include <string>

namespace lic {

struct Result {
    bool ok;              // true = 功能可用（activated 或试用中）
    char state[16];       // activated / trial / expired / invalid / none
    char reason[128];     // 人类可读原因（UTF-8）
    char machine[32];     // 本机机器码（24 字符 + NUL，四源全用）
    int  daysLeft;        // activated: 距到期天数（0=永久）；trial: 剩余试用天数
    long long expiresAt;  // 0 = 永久 / 无
};

// 机器码（四源：CPU / MachineGuid / MAC / 卷序列号；缺失项按空串参与哈希，与 Python 侧一致）
void MachineCode(char out[32]);

// 调试：打印四个源的原始字符串（与 license_lib.py 的 _srcs() 对齐核对用）
void Sources(char cpu[256], char guid[64], char mac[32], char vol[32]);

// 调试：sha256(text) 十六进制（与 Python hashlib.sha256 对拍）
std::string Sha256Hex(const std::string& text);

// 主入口：验授权。dllDir = TIP 所在目录（license.dat / first_run.txt 就在那儿）。
// 结果写 license_state.txt（同目录），供助手侧/自检读取。缓存 5 分钟。
bool FeaturesAllowed(const std::wstring& dllDir, Result* out);

// 供自检/工具用：不做缓存，直接重算
bool CheckNow(const std::wstring& dllDir, Result* out);

}   // namespace lic
