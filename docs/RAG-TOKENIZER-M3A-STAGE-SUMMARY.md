# RAG Tokenizer M3-A 阶段总结

M3-A 已完成 Unicode 分段实现、能力验证和 Agentty 对照。原生 M3 与标题长度计一次的
候选均未通过质量门禁。M3-A 归档在实验分支，分块主线采用已通过门禁的 M2
`84541eb` 作为 tokenizer 基线。

## 完成内容

- 共享严格的 UTF-8 单码点解码。坏字节结束当前段，扫描从下一字节继续。
- Han、平假名、片假名和韩文各自成段，段内输出相邻 bigram，单字可检索。
- 有限范围的非 ASCII Latin、Cyrillic 和 Greek 字母按整段输出，上限为 40 字节。
  ASCII 标识符和符号 token 沿用 M2 的行为。
- 手写 `eval/fixtures/` 用例验证能力是否存在。检索质量依据 Agentty 固定快照和已有
  passage judgments。 [分词契约与评测范围](specs/RAG-TECHNICAL-TOKENIZER.md#65-m3-a-unicode-lite-分段)

独立实验工作树从 `84541eb` 构建后，`rag_test` 通过 88/88，`tool_replay_test` 通过 7/7。

## 长度对照与结项

把 M3 的打分长度替换成相同 chunk 的 M2 长度后，47 条离线用例和 38 条现场 Nomic
用例的首个相关片段名次逐条复现 M2，Unicode fixture 继续复现原生 M3 的行为。
标题面包屑按三份计，占 M2 到 M3 净减少 token 的 80.4%。这给了最后一轮一个
单变量试验。标题在 `doc_len` 中计一次，正文计一次，倒排表仍按现有三份标题计算词频。
语料、chunker、候选 K=16、等权 RRF 和 Nomic 模型均固定。

| 评测项 | M2 | 原生 M3 | M3 标题长度计一次 |
|---|---:|---:|---:|
| 主集 BM25 Hit@1 | 13/30 | 13/30 | 10/30 |
| 主集 BM25 前 16 召回 | 23/30 | 23/30 | 19/30 |
| 主集 BM25 MRR@10 | 0.5075 | 0.5059 | 0.4261 |
| `cancel token ptr` BM25 名次 | 3 | 7 | 候选外 |
| `--auth-header X-API-Key` BM25 名次 | 1 | 2 | 3 |
| Nomic Hybrid 主集前 16 召回 | 24/30 | 23/30 | 24/30 |
| 环境变量查询 Nomic Hybrid 名次 | 16 | 候选外 | 候选外 |

标题计一次的 Hybrid 总召回恢复来自候选交换。调试日志查询从候选外进入第 15 位，
环境变量查询仍无相关候选。两组现场 Nomic 的 Dense-only 名次均一致。最敏感的变化
仍在 BM25 和候选截断处。 [最后一轮离线报告](../results/rag_quality/tokenizer-m3a-heading-length-once-main.json) · [现场报告](../results/rag_quality/tokenizer-m3a-heading-length-once-nomic-main.json)

## 分块起点

从 M2 `84541eb` 开始。首先验证超长源行拆分后仍保留原始行号和字节顺序，再用
Agentty 固定语料验证同一标题下合并短段的质量。原始行号契约使用受控用例，分块
质量关注相关片段召回、候选重复和 chunk 数量。
