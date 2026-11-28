# RAG 分块首个切片

分块基线为 M2 `84541eb`。首个切片保证超长行拆分后的 chunk 仍指向原始文档行号，并
保留原文片段的字节顺序。这样查询结果、人工 passage judgments 和编辑器跳转可以指向
同一段原文。

## Red

`Chunker.OversizedLineFragmentsKeepOriginalSourceSpans` 构造三行文档。第 2 行超过
16 字节，第 3 行是独立正文。测试检查第 2 行各片段的原始行号、拼回后的字节序列和
第 3 行的结束行号。 [测试](../tests/rag_test.cpp)

当前实现可拼回超长原文行，失败集中在来源行号。排除这一条 Red 后，87 项 RAG
回归全部通过。

```bash
cmake --build build --target rag_test -j2
./build/rag_test --gtest_filter='Chunker.OversizedLineFragmentsKeepOriginalSourceSpans'
```

## 最小 Green

在 `src/rag/bm25.cpp` 的 `chunk_document()` 中，把函数开始处的切行和超长行拆分两段
整体替换为下面的代码。每个片段携带 1-based 原始行号；同一原始行拆出的多个片段使用
同一个编号。 [当前实现](../src/rag/bm25.cpp)

```cpp
    struct SourceLine {
        std::string_view text;
        std::size_t number;
    };

    std::vector<SourceLine> lines;
    std::size_t start = 0;
    for (std::size_t i = 0; i <= body.size(); ++i) {
        if (i == body.size() || body[i] == '\n') {
            lines.push_back({
                std::string_view{body.data() + start, i - start},
                lines.size() + 1,
            });
            start = i + 1;
        }
    }

    if (max_chars > 4) {
        std::vector<SourceLine> split;
        split.reserve(lines.size());
        for (const auto& line : lines) {
            const std::string_view text = line.text;
            if (text.size() <= max_chars) {
                split.push_back(line);
                continue;
            }

            std::size_t offset = 0;
            while (text.size() - offset > max_chars) {
                std::size_t cut = offset + max_chars;
                std::size_t guard = 0;
                while (cut > offset + 1 && guard < 4
                       && (static_cast<unsigned char>(text[cut]) & 0xC0) == 0x80) {
                    --cut;
                    ++guard;
                }
                split.push_back({text.substr(offset, cut - offset), line.number});
                offset = cut;
            }
            if (offset < text.size()) {
                split.push_back({text.substr(offset), line.number});
            }
        }
        lines.swap(split);
    }
```

在函数其余部分，将取内容的调用改为 `lines[i].text` 或 `lines[j].text`。

```cpp
            const std::size_t llen = lines[i].text.size() + 1;
            if (taken > 0 && is_safe_break(lines[i].text, chunk_ctx)) break;
            update_context(lines[i].text, chunk_ctx);
```

这里三行分别替换原来的三处，保留各自原位置。组装 `text` 时将 `append()`
替换为 `text.append(lines[j].text)`。重放上下文时使用
`update_context(lines[j].text, ctx)`。

最后用片段携带的编号写入 provenance。

```cpp
            c.line_start = static_cast<int>(lines[begin].number);
            c.line_end = static_cast<int>(lines[end - 1].number);
```

在 `include/my_agent/rag/rag.hpp` 把 `kChunkerIdentity` 改成 `chunker-v2`，使旧缓存的
错误行号失效。重建并运行全部 `Chunker.*` 和 `rag_test`。 [缓存身份](../include/my_agent/rag/rag.hpp)

以上替换已在临时副本验证，`Chunker.*` 为 10/10，完整 `rag_test` 为 88/88。

## 第一轮质量对照

通过行号契约后，尝试让标题和紧随的正文进入同一个块，并在现有预算内合并同节的相邻
短段。固定 M2 tokenizer、embedding 模型、fusion 和 rerank。在 Agentty 的主集与两个
专项检查相关片段召回、前 16 的重叠候选和 chunk 总量。原始版本在该快照输出 10,905
个 chunk，其中 1,862 个只有标题，688 对相邻块去掉首尾空白后正文相同。

当前工作树已复现主集 30 条、标识符 9 条及符号 8 条的 M2 离线逐条名次。基线报告使用
`results/rag_quality/chunker-v1-m2-*.json`。
