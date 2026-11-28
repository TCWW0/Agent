# RAG Technical Tokenizer

状态：M0 证据已冻结；M1 legacy module 提取与等价验收完成；M2-A identifier-parts Green、
资源审计、identifier 专项集及 live Nomic Dense/Hybrid 控制均已完成并通过。M2-B1 resource
guard 与 M2-B2 symbolic technical atoms 的 Green、专项集及质量门禁均已完成。M3-A
作为实验归档，分块以通过门禁的 M2 `84541eb` 为基线。

## 1. 为什么先建立 module

Tokenizer 同时决定 BM25 建库、BM25 查询、质量 bench 的合成查询，以及 local rerank
的 lexical coverage。它应当是一个 in-process、纯计算、无 I/O 的深 module：调用方只学习
一个稳定 interface，规则、UTF-8 扫描和后续技术标识符解析保持在 implementation 内。

当前只有一个生产策略，因此不增加抽象基类、运行时 port、配置对象或 adapter。出现第二个
真实生产策略之前，这些 seam 都是假设性的。

### 1.1 领域适配的层级

Lexical tokenizer 是检索模型的一部分，不是与语料无关的通用预处理。自然语言文档通常把
标点视为边界；技术文档中的 `_`、`::`、`-`、版本点号和 flag 前缀却可能承载 identity。
因此技术 RAG 可以按领域语法定制 tokenizer，但应分层控制：

1. 通用正确性：确定性、大小写、UTF-8 容错、顺序与重复语义；
2. 领域语法：identifier、namespace、version、flag、path；
3. 语料特例：stopwords、synonyms 或专有词表。

当前只推进前两层。第三层必须有真实 corpus evidence 后作为独立实验，不能混入技术语法。
BM25 的索引与查询必须共享同一 analyzer；Dense model 自带的 subword tokenizer 是另一条
表示链，不应与这里的 lexical tokenizer 混为一谈。

## 2. Interface 与版本身份

权威 interface 位于 `include/my_agent/rag/tokenizer.hpp`：

```cpp
[[nodiscard]] std::vector<std::string> tokenize(std::string_view text);
[[nodiscard]] std::string_view tokenizer_identity() noexcept;
```

所有调用方必须通过这个 interface；BM25、rerank 或 bench 不得拥有私有 token 规则。
`tokenizer_identity()` 标识可观察行为。任何可能改变 token 的规则都必须更换 identity，
并写入质量报告。M1 identity 为 `tokenizer-legacy-v1`。

## 3. Legacy V1 contract（M1）

M1 只移动 seam，不改变行为：

- token 按源文本顺序返回，重复 token 保留；
- ASCII alphanumeric run 转为小写，长度小于 2 的 run 丢弃；
- ASCII 标点和空白是分隔符；
- 连续非 ASCII 字节序列按推断的 UTF-8 codepoint 切片；单个切片原样保留，多个切片产生
  重叠 bigram；当前并不识别具体 Unicode script；
- 非法或截断 UTF-8 不抛异常，并保证向前推进；截断尾部按一个原始字节片段保留。输出未
  承诺为合法 UTF-8；
- 不做 stemming、stopword removal、Unicode normalization 或完整 case folding；
- 当前没有最大 token 长度。为了 exact equivalence，M1 不提前加入 guard；V2 引入 guard
  时必须更换 identity；
- 相同字节输入在同一实现上得到确定性相同的 token 序列。

Legacy characterization examples：

| 输入 | Legacy V1 输出 | 已知限制 |
|---|---|---|
| `The Quick-Brown FOX` | `the, quick, brown, fox` | — |
| `a I am` | `am` | ASCII 单字符丢弃 |
| `检索引擎` | `检索, 索引, 引擎` | 非 ASCII 一律视为同类 run |
| `配置BM25参数` | `配置, bm25, 参数` | 只因 ASCII/non-ASCII 切换而分开 |
| `C++` | 空 | 技术语言名丢失 |
| `v1.2` | `v1` | 版本 identity 丢失 |
| `MY_AGENT_DOCS_DIR` | `my, agent, docs, dir` | 没有 whole identity |
| `HybridRrfWeights` | `hybridrrfweights` | 没有 camel/acronym parts |
| `std::string_view` | `std, string, view` | 没有 whole identity |
| `café` | `caf, é` | Latin 被 ASCII 边界拆开 |

## 4. M0 冻结证据

正式 baseline `results/rag_quality/before-tokenizer-optimization.json` 保持不覆盖：

- SHA-256：`d94096fa0a228b97d5acdd49aac8e728ff9f07ae9e298fee91ffb026b839748f`；
- 数据：30 cases，10,905 chunks，candidate K = 16；
- BM25 Hit@1 `13/30`，Hit@4 `17/30`，Recall@10 `21/30`，Recall@16 `23/30`；
- BM25 MRR@10 `0.5075396825`，nDCG@10 `0.5527443260`；
- 30 条逐查询 rank 保存在 baseline 的 `cases` 数组；
- legacy token examples 由 `tests/rag_tokenizer_test.cpp` 固定。

提取前的等权本地复现报告为
`/tmp/my-agent-tokenizer-m0-pre-module-2026-11-08.json`。它只用于 M1 exact-equivalence，
不替代正式 baseline。

词表大小、平均 tokens/chunk、postings 数和查询延迟尚未形成稳定测量口径；M2 改变行为前
补入同一量具，避免把不同采样方法产生的数字当成 tokenizer 差异。

## 5. M1 验收

- implementation 从 `bm25.cpp` 移到独立 `tokenizer.cpp`；
- `rag.hpp` 不再暴露 tokenizer；调用方显式依赖专用 header；
- BM25 build/query、bench 和 rerank 使用同一个 interface；
- tokenizer contract tests 位于独立测试文件，不在 `rag_test.cpp` 重复；
- 质量报告记录 `dataset.tokenizer_identity`；
- characterization tests 全部通过；
- 提取前后 30 条 BM25、retrieval、local-rerank rank 逐条相同，汇总质量指标相同；
- chunk count 不变。Dense-only 不受 tokenizer module 提取影响；M1 的无模型复现不据此声称
  已验证 live Dense。

2026-11-08 验收结果：

- `Tokenizer.*:Bm25.*:Rerank.*`：18/18 通过；
- 完整 `rag_test`：82/85 通过，仅保留 tokenizer 工作前已存在的 3 个 Weighted RRF
  默认权重断言失败；
- M1 报告：`/tmp/my-agent-tokenizer-m1-direct-2026-11-08.json`；
- 30 条查询在 BM25-only、retrieval、local-rerank 三阶段均为 30/30 unchanged；
- Hit@1/4、Recall@10/16、MRR@10、nDCG@10 的版本间 delta 全部为 `0`；
- chunk count 保持 `10,905`，报告记录 `tokenizer-legacy-v1`；
- 本轮 `dense_queries == 0` 且 `hybrid_queries == 0`，因此验收结论只覆盖 legacy tokenizer
  提取的词法与 BM25-fallback 路径，不扩张为 live Dense/Hybrid 结论。

## 6. Technical Tokenizer V2 范围

M2 以失败测试驱动，并将下列行为作为单一 tokenizer 变量：

- whole + parts：snake_case、kebab-case、camelCase、PascalCase、acronym；
- namespace、路径、flags、版本、protocol、error code；
- `C++`、`C#`、`-j2` 等有意义的单字符技术 token；
- 最大 token 长度与 token explosion guard。

M3 再单独处理 UTF-8 decode、script classification 和 CJK run。V2 第一轮明确不包含 Porter
stemming、完整 stopword list、NFKC、完整 Unicode case folding、ICU/utf8proc 依赖，也不
改变 chunking、embedding、candidate K、fusion 或 rerank 权重。

### Agentty 参考取舍

参考实现：

- `agentty/rag-cpp/include/rag/text/tokenizer.hpp`
- `agentty/rag-cpp/src/text/tokenizer.cpp`
- `agentty/rag-cpp/include/rag/lexical/bm25.hpp`
- `agentty/rag-cpp/src/lexical/bm25.cpp`

M2 借鉴其 implementation 形状：单次扫描只收集 candidate，大小写、最小/最大长度、过滤与
派生 token 都集中在一个 flush policy；返回 token vector 的纯、确定性 interface；索引与
查询共用同一分析链。M2-B 的 `max_len` 也应进入这一 flush policy，而不是散落到调用方。

当前不复制 Agentty 的 `Tokenizer` class/options、English stopwords、Porter stemmer、stemming
cache 与按字节 `std::isalnum` 规则：`my_agent` 只有一个真实生产策略，提前暴露配置会扩大
interface；其默认 English 语义和非 ASCII 行为也不适合当前中英文技术语料。

Agentty 还通过 BM25 postings 计算 rerank term coverage，避免重新 tokenization passage。这是
后续可以单独评估的 locality/性能改进，不与 M2-A 标识符语义同时修改。

### 6.1 M2-A：复合标识符

本切片同时覆盖 snake_case、kebab-case、camel/Pascal、acronym 与 namespace，避免为每种
拼写建立零碎测试。最终输出契约为：保留 Legacy V1 已经提供的 identity token，再按源顺序
增加 semantic parts；ordinary prose 不跨空格组合，不为 `_`、`-`、`::` 额外制造 candidate
whole。

独立 camel/Pascal candidate 的规范化 whole 是 Legacy V1 已有 identity，因此继续保留；
snake、kebab、namespace 的 Legacy identity 是结构分隔符两侧的 segment。Title-Case prose
（例如既有 contract 中的 `Quick-Brown`）继续把 `-` 当普通分隔符。

代表性输出：

| 输入 | M2-A 输出 |
|---|---|
| `MY_AGENT_DOCS_DIR` | `my, agent, docs, dir` |
| `HybridRrfWeights` | `hybridrrfweights, hybrid, rrf, weights` |
| `getHTTPResponseCode` | `gethttpresponsecode, get, http, response, code` |
| `HTTPServerError` | `httpservererror, http, server, error` |
| `std::string_view` | `std, string, view` |
| `IconName::AlertCircle` | `iconname, icon, name, alertcircle, alert, circle` |
| `retrieval-cache` | `retrieval, cache` |

结构分隔符内部的 camel/Pascal segment 还要保留 Legacy V1 已经产生的 segment whole。
例如 `IconName::AlertCircle` 在新增 semantic parts 的同时，不能丢掉旧检索词 `iconname`、
`alertcircle`。segment whole 只在该 segment 确实发生大小写拆分时显式补回；普通
`std::string_view` 不因此重复产生 `std`、`string`、`view`。

本切片最终 identity 为 `technical-tokenizer-v2-identifier-parts`。`C++`、`C#`、flags、versions、
protocols、paths、error codes 与 max-length guard 留给 M2-B，不在 M2-A Green 中顺手实现。

M2-A implementation 不变量：

- 单次线性扫描定位 ASCII candidate span，不复制 candidate；
- structural/camel 分析只产生指向输入的 `string_view` parts，最终输出时才分配字符串；
- 独立 camel/Pascal candidate 保留一个 Legacy whole；结构化 candidate 不新增 full whole；
- 结构分隔符内部发生 camel 拆分时，按 `segment whole → semantic parts` 保留层次；
- 不排序、不去重，继续保留重复 token 契约；
- scanner 不决定 whole/parts policy，所有 ASCII 输出集中在一个 candidate emission 函数；
- 非 ASCII run 与 legacy bigram 在本切片逐字节保持不变；
- public interface 不增加 helper、options 或中间分析类型。

M2-A 验收顺序：先让 tokenizer Red 变绿；再增加一个 camel identifier → BM25 partial-query
tracer；随后记录 vocabulary、平均 doc length、postings 和 BM25-only rank 变化。在本切片
完成前不横向增加 flags/path/max-length 测试。

whole+parts Green、兼容性修正与收缩 ablation 的决策证据：

- tokenizer/BM25/rerank 定向回归 `19/19` 通过，camel identifier tracer 可由 `rrf weights`
  命中只含 `HybridRrfWeights` 的目标文档；完整词表审计为 `legacy-only=0`；
- 完整 candidate whole 方案在 10,905 chunks 上把 vocabulary 从 `11,185` 增至 `17,274`
  （`+54.44%`），平均 doc length 从 `85.7617` 增至 `92.3259`（`+7.65%`），postings
  从 `407,520` 增至 `443,438`（`+8.81%`）；
- 9-case identifier 专项集位于
  `eval/agentty_docs_4205c612/judgments/identifiers.passages.json`。完整方案相对 Legacy 为
  6 improved / 0 degraded / 3 unchanged，Hit@1 `0.3333 → 0.7778`，Recall@16
  `0.6667 → 1.0000`；
- 但去掉 `_`、`-`、`::` structured whole 的 ablation 得到完全相同的专项 ranks，同时
  vocabulary 仅为 `11,300`（相对 Legacy `+1.03%`）、平均 doc length `87.2189`
  （`+1.70%`）、postings `413,660`（`+1.51%`）；
- 30-query BM25 主集在收缩方案下 Hit@1/4、Recall@10/16 均与 Legacy 相同，MRR@10 与
  nDCG@10 各提高约 `0.0006`；完整方案则有 1 improved / 2 degraded，并使 Hit@4 下降；
- 使用 `nomic-embed-text:latest`、K=16、等权 RRF 的 live 控制中，Dense-only 30/30 ranks
  不变。收缩方案的 Hybrid 30/30 ranks 不变；完整方案为 2 improved / 2 degraded，并让
  一个相关 passage 从第 16 名掉出候选集；
- 因此拒绝 structured candidate whole，保留收益来源——standalone camel parts 与 nested
  segment 中间层。最终生产 Green 已复现 ablation：定向回归 `19/19`，完整回归 `83/86`
  （仅既有 3 个 Weighted RRF 断言失败），资源数字、9-case 专项 ranks、Dense 30/30 与
  Hybrid 30/30 unchanged 均一致。正式报告位于 `results/rag_quality/` 下的
  `tokenizer-m1-identifiers-focused-baseline.json`、`tokenizer-m2a-final-main.json`、
  `tokenizer-m2a-final-focused.json` 与 `tokenizer-m2a-final-nomic.json`。

### 6.2 M2-B1：resource guards

Agentty 的 `TokenizeOptions` 默认 `max_len = 40`，并在唯一 `flush()` 中执行长度过滤：
`cur.size() <= opts_.max_len` 才进入 stopword/stem/output policy。这一形状值得保留——资源
规则属于 tokenizer emission policy，不属于 BM25、rerank 或调用方；但不能照搬“整个
candidate 超长就全部丢弃”，因为 `my_agent` 的 structured candidate 仍可能包含有用的短
segments。

对 160 个 Markdown 文件、251,119 次 ASCII candidate occurrence 的审计结果：

- candidate span 长度 p50/p95/p99/p99.9/max 为 `4/11/17/26/49` bytes；
- 最终 emitted token 长度 p50/p95/p99/p99.9/max 为 `4/9/12/17/36` bytes；
- 单 candidate 输出数 p95/p99/p99.9/max 为 `2/3/5/11`；
- 当前语料没有 emitted token 超过 40 bytes，也没有 candidate 输出超过 16 个 token。

因此 M2-B1 冻结两个 implementation-private 常量，不增加 public options：

```text
max ASCII emitted token bytes      = 40（inclusive）
max emitted tokens per candidate   = 16
```

40 bytes 保留 UUID（36）与 Git SHA-1（40），主动抑制 SHA-256、base64 和 minified run 等
高基数 identity；16 为当前 corpus 最大值 11 留出约 45% 余量。

输出契约：

| 输入 | M2-B1 输出 | 目的 |
|---|---|---|
| 40-byte ASCII run | 原 token | 上界 inclusive |
| 41-byte ASCII run | 空 | 过滤 pathological token |
| `stable_<41 bytes>_tail` | `stable, tail` | 逐 representation 过滤，不丢整个 candidate |
| `test_agent_timeline_per_event_hash_id_bounds_cost` | 九个源序 parts | 49-byte 合理 candidate 保持可检索 |
| `part00_..._part17` | `part00` 至 `part15` | 每 candidate 最多 16 个输出 |

policy 顺序为：Legacy 单字符过滤 → `<= 40` byte guard → candidate output budget → lowercase
allocation。超长 representation 不占用 16-token budget；budget 按 ASCII candidate 重置，达到
16 后忽略该 candidate 的后续派生表示，下一 candidate 正常处理。输出仍保持源顺序。

Resource guard 还必须约束中间分析状态：不能先把任意数量的 `string_view` parts 收集进
`vector`，最后才截断输出。Green 应使用 bounded buffer 或 streaming emitter，使 pathological
camel/snake candidate 的临时空间为常数。scanner 仍负责定位 candidate，长度与预算规则仍
集中在 emission policy。

本切片 identity 为 `technical-tokenizer-v2-bounded-identifier-parts`。M2-B1 不顺手增加
`C++`、flags、versions、paths 等 grammar；这些 forms 等 resource guard Green 与质量控制完成
后再进入 M2-B2。

M2-B1 Green 验收结果：

- `Tokenizer.*` 为 `5/5`；完整 `rag_test` 为 `84/87`，剩余仍是 tokenizer 工作前已有的 3 个
  Hybrid/RRF 默认权重断言失败；
- 10,905 chunks 上没有 representation 触发 40-byte 或 16-token guard，因此 vocabulary
  `11,300`、平均 doc length `87.2189`、postings `413,660` 均与 M2-A 完全相同；
- 30-query main set 的 BM25 ranks 为 `30/30 unchanged`；9-case identifier set 为
  `9/9 unchanged`。M2-B1 只增加 pathological-input 安全边界，没有改变当前语料质量。

### 6.3 M2-B2：symbolic technical atoms

本切片处理“少量上下文相关标点属于同一个技术 identity”的形式。Agentty tokenizer 会在所有
非 alphanumeric 字符处 flush，因此没有可直接复制的 symbolic grammar；M2-B2 只继续借鉴其
统一 emission policy，让新增 exact representation 与既有 legacy parts 共用 40-byte guard 和
每 candidate 16-token budget。

160-file corpus 的形态计数为：`C++` 118 次、CLI flags 826 次、dotted-number/version-like
spans 685 次、HTTP protocol versions 16 次；`C#` 当前为 0 次，只作为语言符号规则的对称性
契约。path-like spans 有 949 次，但其 whole/basename/extension/segment 表示选择会显著影响
词表与长度，因此留给独立切片，不与本轮混合。

输出契约：

| 输入 | M2-B2 输出 | 说明 |
|---|---|---|
| `C++` | `c++` | 恢复被单字符过滤吞掉的语言 identity |
| `C#` | `c#` | 同上 |
| `C++26` | `c++26, c++, 26` | exact whole、语言 family、Legacy 数字 part |
| `-k` | `-k` | 有符号的单字符 flag 是合法技术 token |
| `-j2` | `-j2, j2` | exact flag + Legacy candidate |
| `--auth-header` | `--auth-header, auth, header` | exact flag + M2-A parts |
| `v1.2` | `v1.2, v1` | exact version + Legacy part |
| `v1.2.3-beta` | `v1.2.3-beta, v1, beta` | exact version + Legacy source-order parts |
| `HTTP/2` | `http/2, http` | exact protocol version + Legacy part |
| `HTTP/1.1` | `http/1.1, http` | 同上 |

负契约：`C + +` 不合并；Markdown `- item` 不是 flag；`Quick-Brown` 保持既有 prose/hyphen
行为；`k1=1.5` 中无 `v` 的小数不在本切片冒充 version；`src/io/auth.cpp` 仍只产生 Legacy path
parts，不产生 path whole。

symbolic exact representation 先输出，随后输出既有 Legacy/M2-A representations；所有表示都
经同一个 `CandidateEmitter`，超长 exact whole 不占 budget，derived parts 仍可继续输出。本切片
不增加 public options，不改变非 ASCII 流程，不引入通用 URL/path parser。Green identity 为
`technical-tokenizer-v2-bounded-symbolic-atoms`。

M2-B2 Green 与评测结果：

- tokenizer/synthetic BM25 定向测试 `7/7` 通过；完整 `rag_test` 为 `86/89`，剩余仍是既有
  3 个 Hybrid/RRF 默认权重断言失败；
- 相对 M2-B1，10,905 chunks 上 vocabulary `11,300 → 11,506`（`+1.82%`），平均 doc
  length `87.2189 → 87.4635`（`+0.28%`），postings `413,660 → 415,266`
  （`+0.39%`）；
- 8-case symbolic 专项 BM25 为 3 improved / 0 degraded / 5 unchanged：`C++26` rank
  `2 → 1`、`--auth-header` `3 → 1`、`--sandbox-backend` `3 → 1`；Hit@1
  `0.625 → 1.000`，MRR@10 `0.771 → 1.000`；
- 9-case identifier 专项为 `9/9 unchanged`；30-query main BM25 为 0 improved / 1
  degraded / 29 unchanged，一条自然语言查询从 rank `7 → 8`，MRR@10 与 nDCG@10 各下降
  约 `0.0006`；
- `nomic-embed-text:latest`、K=16、等权 RRF 的 main control 中，Dense-only `30/30`
  unchanged，Hybrid `30/30` unchanged；local rerank 有 2 条各退一位，其中一条 rank-1
  变为 rank-2；
- symbolic live control 中，Hybrid 为 1 improved / 2 degraded / 5 unchanged，但 Hit@1
  `0.625 → 0.750`、MRR@10 `0.740 → 0.810`，没有 candidate loss。

local rerank 回退的候选诊断表明：symbolic exact tokens 没有直接进入两条自然语言 query；它们
改变了部分文档长度和 BM25 route rank，使等权 RRF 分差轻微移动。Hybrid gold rank 本身保持
不变，但 local rerank 对 retrieval score 做 min-max normalization 后，临界候选被 lexical
coverage 项反超。这是可解释的下游敏感性，不是 Dense 漂移。

决策：保留 M2-B2。其专项 exact-identity 收益明确，资源增幅远小于被拒绝的 structured whole，
且 main Hybrid 没有 rank 或 candidate 回退。local rerank 的两条回退作为已知代价保留，不用
专项满分掩盖；后续若采用 postings-based coverage、BM25F/identity field 或调整 local rerank，
必须作为独立变量评估，不能在 tokenizer 切片中顺手修正。

正式报告：

```text
results/rag_quality/tokenizer-m2a-symbolic-focused-baseline.json
results/rag_quality/tokenizer-m2b2-main.json
results/rag_quality/tokenizer-m2b2-identifiers.json
results/rag_quality/tokenizer-m2b2-symbolic-focused.json
results/rag_quality/tokenizer-m2a-nomic-symbolic-baseline.json
results/rag_quality/tokenizer-m2b2-nomic-main.json
results/rag_quality/tokenizer-m2b2-nomic-symbolic.json
results/rag_quality/tokenizer-m2b2-nomic-main-diagnostics.json
```

### 6.4 M2 收口：path whole 与 error-code 特例暂不实现

M2-B2 后对 path/file forms 做了单独 corpus 审计：常见源码、配置与文档扩展名的 filename-like
occurrence 约 `1,687` 次，涉及约 `1,041` 个不同 basename；dot-prefixed forms 约 `1,077`
次、`520` 个不同值；更宽的 path-like span 约 `949` 次。直接增加 `auth.cpp`、
`settings.json` 或完整 `src/io/auth.cpp` whole 会引入大量高基数 term，并让所有包含文件引用的
文档承担额外 length-normalization 成本。这与 M2-A 已拒绝 structured whole 的风险同形。

当前 parts 已可支持 path 的部分匹配：`src/io/auth.cpp` 产生 `src, io, auth, cpp`，内部 camel
identifier 仍有 semantic parts。若未来需要 exact filename/path identity，应优先实验独立
identity field、BM25F 或不计入正文长度的 synonym/overlap token，而不是在当前扁平 token 序列
中增加 whole。

常见 error forms 目前也已被现有规则覆盖：`EACCES` 是普通 ASCII token，HTTP `401/429` 是
数字 token，`ERR_CONNECTION_RESET`、`std::errc::...` 可由 identifier/namespace parts
检索。重新增加它们的 structured whole 会回到 M2-A 已否决的表示。因此 M2 不再新增 path
whole 或 error-code 专用 grammar；后续主线转入 M3 UTF-8 decode、script boundary 与 CJK run。

### 6.5 M3-A Unicode-lite 分段

固定 Agentty 语料的 160 篇 Markdown 均可严格解码为 UTF-8。按 Unicode 字符名粗分，Han
出现 28 次，平假名和韩文各 2 次，集中在 [i18n 文档](../../eval/agentty_docs_4205c612/docs/design/i18n.md)。
片假名的行为由定向用例验证。非 ASCII Latin 字母出现 14 次，Cyrillic 42 次，Greek 19 次。
希腊字母在技术说明里也有独立含义，例如 [水印文档中的 γ](../../eval/agentty_docs_4205c612/docs/CLAUDE_WATERMARK.md#L88)。
小型手写用例固定放在 [`eval/fixtures/`](../../eval/fixtures/README.md)，用来验证分词和
检索行为是否存在。检索质量与门禁以 [Agentty 固定语料及 judgments](../../eval/agentty_docs_4205c612/README.md)
为准。非法序列由契约测试构造。

#### 分段与输出

- Han、平假名、片假名和韩文各自成段。同类段有一个码点时输出该码点，有多个时按源顺序
  输出每对相邻码点，保留重复，包括段尾的 bigram。
- 假名长音符 `ー`（U+30FC）跟随当前平假名或片假名段。其他位置按分隔符处理。
  中点 `・`（U+30FB）是分隔符。[Unicode Script Property](https://unicode.org/reports/tr24/#Script_Extensions)
- 连续的非 ASCII Latin、Cyrillic 或 Greek 字母各自成段，整段按原始字节输出，最长
  40 bytes（含）。超过上限时丢弃当前段，从下一段继续。ASCII 与非 ASCII 之间始终切段，
  因此 `café` 仍输出 `caf, é`。ASCII candidate 和 symbolic atoms 沿用 M2 规则。
- 其余码点视为分隔符，包括标点、emoji、组合标记以及范围表外的字符。
- 按 RFC 3629 校验 UTF-8。截断、非法首字节或 continuation byte、非最短编码、surrogates
  和超过 U+10FFFF 的编码均结束当前段。失败位置前进一字节并继续解码，输出中只保留有效
  UTF-8。由此改变了 V1 遇到截断尾部时保留原始字节的行为。 [RFC 3629 §4](https://www.rfc-editor.org/rfc/rfc3629.html#section-4)

本切片选用以下码点范围，端点均包含。

| 类别 | 码点范围（十六进制） |
|---|---|
| Han | `3005`, `3007`, `3400–4DBF`, `4E00–9FFF`, `F900–FA6D`, `FA70–FAD9`, `20000–2A6DF` |
| 平假名 | `3041–3096`, `309D–309F` |
| 片假名 | `30A1–30FA`, `30FD–30FF`, `31F0–31FF` |
| 韩文 | `1100–11FF`, `3131–318E`, `AC00–D7A3` |
| 非 ASCII Latin | `00C0–00D6`, `00D8–00F6`, `00F8–017F` |
| Cyrillic | `0400–0481`, `048A–052F` |
| Greek | `0391–03A1`, `03A3–03A9`, `03B1–03C9` |

| 输入 | 输出 |
|---|---|
| `检索，配置` 或 `检索🔍配置` | `检索, 配置` |
| `検索エンジン` | `検索, エン, ンジ, ジン` |
| `サーバー・テスト` | `サー, ーバ, バー, テス, スト` |
| `配置BM25参数` | `配置, bm25, 参数` |
| `caféприγ` | `caf, é, при, γ` |
| `检索` + 非法字节 + `配置` | `检索, 配置` |

`tokenize()` 继续作为契约测试与生产调用的入口。Green 的 tokenizer identity 为
`technical-tokenizer-v3-unicode-lite-cjk-boundaries`。

#### Red 验证

重新构建后，`Tokenizer.*:Bm25.*` 通过 15/18。失败项覆盖 CJK 分段、非法 UTF-8 恢复和
V3 identity。清理 RRF 测试前，完整 `rag_test` 通过 84/90，另有三项已有的默认权重断言失败。

- `Hybrid.FusesBm25AndDenseIntoRRFOrder`
- `Hybrid.ZeroCosineChunksStayOutOfDenseRank`
- `HybridCandidates.PreservesPerRouteScoresAndOneBasedRanks`

RRF 测试改用显式权重并合并重复断言后，完整 `rag_test` 通过 84/87，剩余三项均为 M3-A Red。

#### Green 与能力验证

重新构建后，`Tokenizer.*:Bm25.*` 通过 18/18，完整 `rag_test` 通过 87/87，
`tool_replay_test` 通过 7/7。后者覆盖共享 UTF-8 decoder 的 estimator 调用路径。

[Unicode fixture](../../eval/fixtures/unicode_cjk_boundaries/README.md)用 9 篇手写 Markdown
和 11 条查询验证分段对候选的影响。两条带全角逗号或 emoji 的查询，相关正文均从第 3
升至第 2。含相同界面文字的干扰片段分别由第 1 降至第 3 和第 4。Cyrillic 查询
`приоритет` 的相关结果保持第 1，含 `сверхприоритетный` 的界面标签退出候选。

#### Agentty 固定语料质量门禁

用同一版 quality ladder 分别链接 `84541eb` 的 tokenizer 和当前 V3 实现。两版使用相同
语料、judgments、chunker、候选 K=16、等权 RRF（k=60）及相同 rerank。Nomic 对照使用
`nomic-embed-text:latest` 和同一份文档向量缓存。固定语料的三个离线 M2 对照复现了归档
的逐条排名。现场 M2 main 对照有一条代理查询的 Dense 和 Hybrid 名次从归档的第 1 变为
第 2，故 live 结论采用本轮同环境的 M2/M3 两组结果。

| 评测 | M2 → M3 |
|---|---|
| 30 条主集 BM25 | 5 条前进、2 条回退，Hit@1 `13/30 → 13/30`，MRR@10 `0.5075 → 0.5059` |
| 9 条标识符专项 BM25 | `cancel token ptr` 第 `3 → 7`，其余 8 条名次相同 |
| 8 条符号专项 BM25 | `--auth-header X-API-Key` 第 `1 → 2`，其余 7 条名次相同 |
| 现场 Nomic Dense-only | 主集 30/30 和符号专项 8/8 名次相同 |
| 现场 Nomic Hybrid | 主集 MRR@10 `0.4799 → 0.4823`，3 条前进、1 条掉出前 16，候选召回 `24/30 → 23/30`。符号专项 8/8 名次相同 |

固定语料的 chunk 数保持 10,905，词表 `11,506 → 11,177`（−2.86%），平均文档长度
`87.4635 → 77.3229`（−11.59%），postings `415,266 → 393,693`（−5.19%）。
索引词项总次数 `953,789 → 843,206`。面包屑分隔符 `›` 和破折号 `—` 分别减少
65,777 和 26,361 次，占净减少量约 83%。主集本轮热缓存建库 `1.955 → 1.965 s`，
平均 BM25 查询 `1.652 → 1.683 ms`。这两个耗时来自单次对照。

对三个固定评测集中变动的 9 条 BM25 查询，逐条核对了查询 token、相关片段及两版前 16
候选中的共同项。查询 token、比较对象的 TF 和 DF 一致，换位来自 `doc_len / avgdl` 的
变化。以下列出每条的相关片段名次及发生换位的候选。

| 查询 | 相关片段名次 | 与相关片段换位的候选 |
|---|---|---|
| `go back to an earlier point in a conversation` | `12 → 11` | `website/configuration.md:89` |
| `list of environment variables for retrieval` | `8 → 12` | `website/configuration.md:70,80,94` 和 `website/environment.md:12` |
| `why landlock can't stop shell commands from writing files` | `7 → 6` | `website/sandboxing.md:203` |
| `long running background commands like dev servers` | `1 → 2` | `agent_panel/09_permissions.md:52` |
| `the model writes files with shell commands instead of the edit tool` | `8 → 7` | `website/acp.md:133` |
| `use a local model through ollama` | `6 → 5` | `website/content/guides/run-ai-coding-agent-locally-with-ollama.md:49` |
| `connect agentty to zed as an agent` | `2 → 1` | `website/content/blog/agentty-0-2-12-acp-and-retrieval.md:17` |
| `cancel token ptr` | `3 → 7` | `agent_panel/08_composer.md:448,451,455` 和 `design/streaming.md:84` |
| `--auth-header X-API-Key` | `1 → 2` | 同文件的 `auth.md:45`，BM25 分由 36.8545 升至 36.9199 |

Hybrid 候选丢失发生在环境变量查询。M2 的相关块 `website/configuration.md:40–45`
以 BM25 第 45、Dense 第 10 融合到第 16。M3 中该块的 BM25 路排名降为第 53，Dense
最佳相关名次仍为第 10。即使按 Dense 第 10 计算，该块的融合分上限也只有
`1/113 + 1/70 ≈ 0.02314`，低于 M3 第 16 名的 `0.02372`。同一查询的 local rerank
从第 15 变为无相关候选。主集 local rerank 另有 4 条前进和 1 条从第 1 退至第 2。

**门禁暂未通过。** Agentty 标识符与符号专项的回退以及主集 Hybrid 候选丢失仍需处理。
长度对照见下节。

报告位于 `results/rag_quality/`，文件前缀为 `tokenizer-m3a-`。其中 `unicode-fixture`
及其 `m2-control` 保存能力验证的候选证据，`nomic-env-m2-control` 与 `nomic-env-m3`
保存环境变量查询的两路候选诊断。

#### 长度归一化对照

本地 Agentty 的 BM25 用同一个 tokenizer 建库和查询，将输出 token 数作为 `doc_len`，
并在索引整理时计算 `avgdl`。建库输入是标题上下文和正文各一份。
[Agentty 建库与长度统计](../../../agentty/rag-cpp/src/lexical/bm25.cpp)

在临时评测副本中比较了三组。A 使用 M2 词项和 M2 长度，B 使用原生 M3，C 使用 M3
词项和 M2 的逐 chunk `doc_len` 及 `avgdl`。应用旧长度前逐个校验 chunk 的路径、
行号、正文和上下文。C 保持 M3 的倒排表、词表 11,177 和 postings 393,693，
平均长度为 M2 的 87.4635。三组共用 judgments、候选 K=16、等权 RRF（k=60）及 rerank。
现场对照使用同一版 Nomic 模型和同一份文档向量缓存。

| 查询或指标 | A，M2 | B，M3 | C，M3 词项和 M2 长度 |
|---|---:|---:|---:|
| `cancel token ptr` BM25 名次 | 3 | 7 | 3 |
| `--auth-header X-API-Key` BM25 名次 | 1 | 2 | 1 |
| 环境变量查询 BM25 名次 | 8 | 12 | 8 |
| 环境变量查询 Nomic Hybrid 名次 | 16 | 候选外 | 16 |
| Nomic Hybrid 主集前 16 召回 | 24/30 | 23/30 | 24/30 |

C 的 47 条离线用例和 38 条现场 Nomic 用例均逐条复现了 A 的首个相关片段名次，覆盖
报告中的全部可用阶段。恢复长度足以解释本轮固定语料上的换位，包括回退和前进。
手写 Unicode fixture 中，C 保留了 B 的预期候选表现。带全角逗号或 emoji 的两条查询，
相关正文仍由第 3 升到第 2，两条菜单干扰项退出首位。

逐 chunk 统计显示，正文 token 数从 385,511 降到 363,821，标题面包屑按一份计从
189,426 降到 159,795。应用当前三倍计数后，上下文贡献了 88,893 个净减少 token，
约占全库净减少量的 80.4%。这个分布支持下一轮单独比较标题上下文的长度计入方式。

诊断报告位于 `results/rag_quality/`，文件名为
`tokenizer-m3a-length-control-<suite>-m3-m2-lengths.json`。C 用于定位分数变化来源。
原生 M3 的门禁状态以本节之前的质量评测为准。

#### 结项对照

最后一轮将标题面包屑在 `doc_len` 中计一次，正文计一次，保留现有倒排词频和固定评测设置。
主集 BM25 的前 16 召回相对 M2 从 23/30 变为 19/30。现场 Hybrid 前 16 召回为 24/30，
其中调试日志查询恢复，环境变量查询仍掉出候选。标识符和符号专项仍有回退。
M3-A 以实验归档收尾，分块采用 M2 `84541eb`。 [M3-A 阶段总结](../RAG-TOKENIZER-M3A-STAGE-SUMMARY.md)

## 7. 测试矩阵

| 层级 | 正例 | 负例/守卫 | 目的 |
|---|---|---|---|
| Legacy characterization | ASCII、数字、CJK bigram、混合输入 | 空串、标点、非法 UTF-8 | 证明 M1 无行为变化 |
| Technical identifiers | whole+parts、namespace、path、flag、version | 普通 prose 不过度组合 | 证明技术 identity 可检索 |
| Resource guards | 合理长标识符 | hash/base64/minified、超长 run | 控制词表与 doc length |
| Unicode-lite | Han、Latin、Cyrillic、emoji 分段 | 截断/非法 UTF-8、跨 script | 不产生跨 script bigram |
| Retrieval | synthetic exact-token cases | 原 rank-1 regression | 将 token 变化追到 BM25 rank |
| Quality ladder | 30-query main set | Dense/chunk count 控制 | 做单变量整体评估 |

## 8. 实验变量与拒绝条件

比较 Legacy V1 与 Technical V2 时，只改变 tokenizer identity。固定语料、judgments、chunker、
embedding model/recipe、candidate K、RRF k/weights 和 rerank 参数。先看 BM25-only，再验证
Dense-only 逐条不变，最后观察 Hybrid 与 local rerank 的传播。

以下任一项需要拒绝或收缩规则：

- 新技术 case 没有可解释的 token/rank 收益；
- 既有 rank-1 case 丢失且无法逐条解释；
- Dense-only rank 或 chunk count 改变；
- vocabulary、平均 doc length、postings、build/query latency 显著膨胀；
- ordinary prose 产生大量 whole+parts token；
- 无法从变化的 BM25/rerank evidence 追溯到具体 token；
- 用当前全英文 30-query main set 对 CJK 质量作泛化结论。
