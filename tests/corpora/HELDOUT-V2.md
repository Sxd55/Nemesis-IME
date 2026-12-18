# 独立合成诊断 V2（首次运行前冻结）

日期：2026-10-21。160 例，每类40例：多字简拼、混拼、日常整句、全拼短语/技术。JSONL字段为 id/category/input/expected；评测适配器可转换为 category、input、expected 三列TSV。

SHA256：`e411f3a526fccc61178463e21c864a070c23a457cac6031cf0587cf24ca73e8a`。

独立执行者仅先读取 `tests/native-quality-benchmark.cpp` 的输入格式，未读取引擎/词库/模型实现、SentenceModelData或旧500例内容，未运行引擎。撰写时人工纠正了拼音与标签错误，然后冻结本哈希与 manifest；冻结前无候选结果反馈。冻结记录在 `artifacts/memory-experience-20261021/heldout-v2-freeze.json`，TSV适配在同目录。

这是原创合成测试，不能代表自然用户分布或市场准确率。成语比例偏高，整句为短日常表达，混拼组合不是自然频率抽样。首次观察结果后应作为回归集，不再称未见盲测；禁止修改标签追随输出、逐词硬编码或纳入模型训练。独立撰写不保证与旧集合词面零重合，交叉重合应在冻结后单独报告。

冻结后检查：与V1有11条 input+expected 完全重合，19条汉字目标重合，V2内部无重复。报告完整160时必须同时解释重合；真正不重合子集149条。

作者在未看任何引擎输出时又发现 `v2-phrase_full-33` 的 `jixuejiaoyu/继续教育` 拼音作者错误（应为 ji xu jiao yu）。保留原JSONL和哈希，评测排除此条并报告原因。有效159条，其中与V1不重合148条。机器记录为 `artifacts/memory-experience-20261021/heldout-v2-errata.json`。
