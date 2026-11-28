# Unicode segmentation fixture

These hand-written passages verify that the M3-A lexical behavior is present.
Retrieval quality is measured on the fixed Agentty corpus and judgments.
[Agentty snapshot](../../agentty_docs_4205c612/README.md)

The Chinese menu passages are decoys for queries copied from interface text.
The relevant passage explains how to configure retrieval. The Russian label is a decoy for
the exact word `приоритет`. The other cases cover exact and partial CJK
overlap, mixed technical identifiers, Japanese kana boundaries, Hangul, and
accented Latin text.

Run the BM25-only comparison with the same corpus and judgments for each
tokenizer. The diagnostics show how the menu and Russian label candidates
change. Copy the documents to a temporary directory for the generated index
cache.

```sh
fixture_run_dir=$(mktemp -d)
cp -R eval/fixtures/unicode_cjk_boundaries/docs "$fixture_run_dir/docs"
env -u MY_AGENT_EMBED_MODEL build/rag_quality_ladder \
  "$fixture_run_dir/docs" \
  eval/fixtures/unicode_cjk_boundaries/judgments.passages.json 16 \
  --bm25-weight 1 --dense-weight 1 \
  --diagnose-query '检索，配置' --diagnose-query '检索🔍配置' \
  --diagnose-query 'приоритет'
```
