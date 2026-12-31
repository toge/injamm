# Changelog

## Unreleased

- `perf(runtime): filters.hpp の数値・文字列フィルタの重複走査と不要な一時文字列確保を削減する（#162）` — `is_float_text()`（`find_first_of(".eE")` の 1 パス判定）を導入し、`apply_numify` と `apply_int_filter` の 10 箇所で行っていた `find('.') || find('e') || find('E')` の 3 パス走査を置き換えました。`apply_numify` は `std::to_chars` のスタックバッファから桁区切りカンマ付き出力を `str` へ直接書き込み、`int_filter::neg` は `std::string("-") + ...` の一時確保を廃止し、`int_filter::zerofill` は `std::to_string` + `erase` + 文字列連結を `std::to_chars` と `str` の直接 resize に置き換えました。`replace` は未出現時の早期 return と `reserve` を追加し、`urlencode` は全て unreserved な場合のヒープ確保を回避し、`indent` は改行なしの場合の早期 return と `reserve` を追加しました。`repeat` は 2 冪倍増（O(log N) 回の append）に変更しました。計測（GCC 16.2.1、`-O3 -DNDEBUG -march=native -std=c++23`、7 ラウンド中央値、フィルタ単体）: `numify_int` 74.5→58.6 ns/call（-21.3%）、`numify_float` 86.7→76.2 ns/call（-12.1%）、`neg` 40.2→28.2 ns/call（-29.9%）、`zerofill(25)` 45.4→27.4 ns/call（-39.6%）、`is_neg` 28.2→18.0 ns/call（-36.2%）、`replace` 非一致 31.5→11.9 ns/call（-62.2%）、`replace` 一致 5299.5→4545.1 ns/call（-14.2%）、`urlencode` 全 unreserved 505.2→272.4 ns/call（-46.1%）、`indent` 改行なし 32.1→11.7 ns/call（-63.6%）、`indent` 複数行 168.9→110.5 ns/call（-34.6%）、`repeat(7)` 36.1→19.7 ns/call（-45.4%）、`repeat(10000)` 36,886.3→222.0 ns/call（-99.4%）。`urlencode` の混在入力は単体計測で新旧とも約 610 ns/call 前後と劣化なしです。`replace` の末尾追記は `std::string::npos` ではなく残り長を渡し `!INJAMM_HAS_EXCEPTIONS` の定数評価でも欠落しないようにし、`repeat` は 32bit 環境向けに `size_t` 乗算の上限クランプを追加しました。`tests/test_injamm_part2f.cpp` に `numify` 指数表記・`neg`/`zerofill` の `INT64_MIN`、空 old の `replace`、`replace` 非一致、`urlencode` 無変換、`indent` 改行なし、`repeat(0/1/7/10000)` の境界テストを追加しました。

- `perf(runtime): bytecode の move 時 rebind_views() を廃止し copy 時のフィルタ文字列再束縛を O(1) インデックス参照化する（#161）` — `bytecode(bytecode&&)` / `operator=(bytecode&&)` から `rebind_views()` の全走査を削除しました。エラーメッセージが `template_storage` 内を指す場合は move 前に `std::less_equal<void const*>` の O(1) 範囲判定でオフセットを記録し、move 後の新しい storage へ再束縛します（`rebind_error_view()` は copy 経路で使用）。`string_filter_entry` に `str_arg1_idx` / `str_arg2_idx`、`bc_var_ref::section_op` に `str_arg1_idx`（`UINT32_MAX` = 未設定）を追加し、`bc_compiler::stabilize_filter_strings()`・`bytecode_ct_compile::to_bytecode()`・`.bc` ローダで literals 登録時にインデックスを保存するようにしました。copy 時の `rebind_views()` はインデックスで直接再束縛し、未設定の手組みエントリのみ従来の内容一致探索へフォールバックします。copy は shared_ptr を共有する partial を再走査しないよう再帰呼び出しも削除しました。`.bc` v7 形式は不変です。計測（GCC 16.2.1、`-O3 -DNDEBUG -march=native -std=c++23`、5 ラウンド中央値、`replace` フィルタ 100 個・literals 約 400 件の bytecode）: copy 69,323.7→7,763.1 ns/call（約 8.9 倍高速化）、move の往復 114,041.7→17.2 ns/call（約 6,600 倍高速化）。`tests/test_injamm_part2f.cpp` にフィルタ付き bytecode の copy construct / copy assign / move construct / move assign、partial 付き copy/move、`.bc` 往復、エラー付き bytecode の move 後メッセージ保持テストを追加。

- `perf(vm): #160 の単純セクションフラグを命令内パディングへ格納し非単純ボディの性能回帰を解消する（#190）` — `section_simple_flags` の別ベクタを廃止し、`bool section_simple` を `bc_instruction` の既存パディング（`op` 直後）へ格納して `sizeof(bc_instruction) == 16` を `static_assert` で維持した（追加アロケーションなし・例外を投げないため `recompute_section_simple_flags*()` に `noexcept` を付与）。`run_section_on_field` / `run_section_filtered_vec` は `instr.section_simple` を直接参照する。また `execute_section_simple_range` から到達不能な `emit_var` / `emit_var_raw` ケースを削除したことで GCC が `handle_emit_var` の現在値フィールド走査を `execute_impl` へ過剰インライン展開し、非単純ボディ（`{{value}}`）の `execute_impl<Item>` が肥大化して約 +7.5% 劣化していた問題を、当該走査を `INJAMM_NOINLINE` の `emit_var_visit_current` へ分離して解消した。`.bc` v7 のバイナリ形式は変更なし。計測（GCC 16.2.1、`-O3 -DNDEBUG -march=native -std=c++23`、7 ラウンド中央値）: 200 グループ×1 要素の長い単純ボディ（literal＋litvar 20 組）のネストループで 57,900.6→54,663.9 ns/call（-5.6%）、20 グループ×5 要素の短い単純ボディ `[{{value}}]` のネストループで 2,827.5→2,461.9 ns/call（-12.9%）、非単純ボディ `{{value}}` のネストループで 7,978.6→7,818.5 ns/call（-2.0%）、`config_like` 468.0→463.0 ns/call（-1.1%）。`tests/test_injamm_part2f.cpp` の既存テストは `ins.section_simple` を参照するよう更新し、`tests/test_injamm_part2c.cpp` の手組み命令初期化を新レイアウトへ追従させた。

- `perf(vm): セクション単純ボディ判定をコンパイル時フラグ化する（#160）` — `bytecode` に `section_simple_flags`（命令列と同長の `std::vector<std::uint8_t>`、単純セクションが存在する場合のみ確保、シリアライズせずコンパイル／ロード／NTTP `to_bytecode` 時に `recompute_section_simple_flags*()` で再計算）を追加し、`run_section_on_field` / `run_section_filtered_vec` がセクション進入ごとにボディ命令列を走査する処理を O(1) の `is_section_simple_body(pc)` 判定へ置き換えた。判定条件は従来どおり `emit_literal` / `emit_litvar` / `emit_litvar_raw` のみ（#132 の Config 回帰条件を維持）。`execute_section_simple_range` からは事前判定で到達不能になった `emit_var` / `emit_var_raw` ケースを削除した。`.bc` v7 のバイナリ形式は変更なし。計測（GCC 16.2.1、`-O3 -DNDEBUG -march=native -std=c++23`、5 ラウンド中央値）: 200 グループ×1 要素の長い単純ボディ（literal＋litvar 20 組）をネストループで描画するケースで 54,393.1→51,710.8 ns/call（-4.9%）、20 グループ×5 要素の短い単純ボディ `[{{value}}]` のネストループで 3,247.6→2,709.4 ns/call（-16.6%）。`tests/test_injamm_part2f.cpp` に単純ボディ／非単純ボディ／フィルタ付きセクションのフラグ確認と `.bc` 往復テストを追加。

- `perf(vm): 比較 RHS の事前パース・特殊変数・.size 判定と RHS パスヒントをキャッシュする（#159）` — `bc_var_ref` に実行時キャッシュ（`compare_rhs_int64` / `compare_rhs_uint64` の union、`compare_rhs_special`、`compare_rhs_is_size`、`compare_rhs_path_indices` / `compare_rhs_path_hint_len`）を追加し、`handle_emit_if_cmp` から 64bit 整数リテラル比較の毎回パース、`loop.*`/`loop.parent.*` RHS の `classify_special_var`、変数 RHS の `.size` 終端判定と `classify_special_var` を排除した。RHS の `.size` 解決は `bc_var_ref`（複数 vector/string 内包）をローカル構築せず、基底キーを直接受け取る `resolve_size_ref_key` へ分離し、`compare_rhs_field_index` と事前解決ヒントを利用する。ループ束縛の比較 RHS はローカル `std::string scratch`＋`rhs_scratch.assign(scratch)` の二重保持を廃止し、既存の `rhs_scratch` を再利用する。これらのキャッシュは `.bc` 形式（v7）には追加せず、ローダの `re_resolve_var_ref<T>`（冪等に再構築）と NTTP の `to_bytecode` で `compare_rhs_text` 等から再構築する（既存 `.bc` との互換性維持）。ドット区切り RHS 比較は `for_each_field` に `compare_rhs_path_indices` を渡し、実行時の階層別線形探索をヒント付き O(1) アクセスへ置き換える。計測（GCC 16.2.1、`-O3 -DNDEBUG -march=native -std=c++23`、5 ラウンド中央値、`examples/benchmark.cpp` 相当の一時ベンチ）: `uint64_lit`（`UINT64_MAX` リテラル比較）52.1→37.1 ns/call、`int64_min`（`LLONG_MIN` リテラル比較）51.5→41.1 ns/call、`loop_index_rhs`（20 要素セクション内の `this == loop.index`）494.9→401.8 ns/call、`size_rhs`（20 要素セクション内の `qty == root.items.size`）1412.3→806.7 ns/call、`dotted_rhs`（20 要素セクション内の `this == inner.v`）907.2→798.1 ns/call、`binding_str_rhs`（20×2 要素のネスト束縛文字列比較）4189.4→3955.9 ns/call。`tests/test_injamm_part2g.cpp` に int64/uint64 境界・`loop.index` RHS・`.size` RHS・ドット区切り RHS・束縛文字列 RHS の実行および `.bc` 往復（キャッシュ再構築）テストを追加。

- `perf(vm): map/set/forward_iterable セクションの child_exec 構築をループ外へホイストする（#158）` — `bytecode_exec.hpp` の `map_like` / `set_like` / `forward_iterable` 分岐で、空チェック後に要素型ごとの `bc_executor` を再利用コンストラクタ＋`set_value` で 1 個だけ構築し、`bind_loop_elem_init` と `filtered_shared_` 参照もループ外へ括り出した。`map_like` / `set_like` の `rbegin` 非対応 `bwd` フォールバックでは一時イテレータベクタに `reserve(sz)` を追加し、サイズ不明 `forward_iterable` の `bwd` 経路はイテレータ実体化を 1 パスで行って `temp.size()` からサイズを得る（前方走査は追加確保を避けて直接走査を維持）。`ct_glz_reflectable` は `bc_loop_state` と共有スクラッチポインタのみをフィールド fold 外へホイストした（フィールド型が異なるため `bind_loop_elem` 初期化と `child_exec` 構築は型ごとに 1 回行い、`set_value` は使用しない）。空コンテナおよび `kept_count == 0`（`take(0)` 等）の早期リターンを `map_like` / `set_like` / `forward_iterable`（`size()` あり）/ `ct_glz_reflectable` に追加し、空・0 件時に `child_exec` や `join_scratch`、`bwd` 用 `temp` を構築しない。計測（GCC 16.2.1、`-O3 -DNDEBUG -march=native -std=c++23`、5 ラウンド中央値、map/set/forward_list 20 要素）: `map_fwd` 1274.4→1221.3 ns/call、`map_rev` 1373.9→1307.7 ns/call、`map_join` 927.3→856.2 ns/call、`umap_rev` 1370.2→1319.3 ns/call、`set_fwd` 580.1→563.2 ns/call、`set_rev` 656.5→633.4 ns/call、`uset_rev` 657.0→551.5 ns/call、`set_join` 613.4→595.4 ns/call、`fl_fwd` 973.3→953.3 ns/call、`fl_rev` 1016.9→1004.6 ns/call、`fl_join` 643.2→590.4 ns/call、`refl_fwd` 180.8→175.4 ns/call、`refl_rev` 181.6→180.6 ns/call、`refl_join` 151.4→136.8 ns/call。`tests/test_injamm_part2f.cpp` に map/set/forward_list の forward・reverse・join・continue と `loop.index`/`loop.size` の再利用パリティテストを追加。

- `perf(vm): execute_impl の dispatch_table const 化と stride 算術ジャンプ・join_scratch 遅延宣言（#178）` — `bytecode_exec.hpp` の GCC computed goto `dispatch_table` を `void* const` にして `.rodata` 配置可能にし、実行時オペコード範囲チェックは `[[unlikely]]` 分岐で範囲外時に `syntax_error` を返す形を維持（ロード時は `validate_bc_one` の `is_valid_opcode` で検証済み）。ベクタセクションの stride を含むフィルタ列で、出力 index から各 op を逆順に O(ops) で逆算する算術ジャンプを導入し、`kept()` の 1 要素ずつ走査を排除（`skip`/`take`/`take_last`/`skip_last`/`reverse`/複数 stride の複合も対応）。要素数変換は `section_op_next_len` に共通化して `kept_count` と共用。map/set/forward_iterable/reflectable の `join_scratch` を `std::optional<std::string>` にして `has_join` 時のみ初回 `emplace()` し容量を再利用（非 join セクションでの `std::string` 初期化を回避）。計測（GCC 16.2.1、`-O3 -DNDEBUG -march=native -std=c++23`、3 ラウンド中央値）: `stride(1,1000)` N=100000 を 100 要素だけ描画するテンプレートで 176,697→2,868.5 ns/op（約 61.6 倍）、5 要素の単純セクション 123.4→121.4 ns/op（約 1.6% 改善）。`tests/test_injamm_part2e.cpp` に `stride(1,1000)`・`stride(3,0)`・`stride(2,3)` の単体/全ペア、および 10000 要素での stride+reverse+skip/take パリティテストを追加。

- `perf(nttp): render_partial の compute_partial_closure をキャッシュし、ct_var_ref に has_dot を保持する（#179）` — `detail::nttp_partial_closure_data<Data, PartialName>` を追加し、固定 partial 名 `render_partial` の `static_assert` 用評価と `nttp_selected_partial_holder` 内の再評価を 1 回の constexpr 計算に統合。`ct_var_ref` に `bool has_dot` を追加し、`add_var_ref*` 時に 1 回だけ '.' を走査して `ct_is_unrollable_var_ref` / `ct_filter_chain_end` / `ct_emit_var` / `ct_vec_body_one_resolvable` / `ct_emit_vec_body_one` / `to_bytecode` の再走査を排除した。計測（GCC 16.2.1、`-O3 -DNDEBUG -std=c++23`、3 ラウンド中央値）: `to_bytecode`（512 var_refs、長キー）24,558→21,048 ns/op（約 1.17 倍）、`ct_is_unrollable_var_ref` 512 回 7,547→562 ns/iter（約 13.4 倍）。`tests/test_ct_exec_crosscheck.cpp` に `has_dot` 事前計算の回帰テストを追加。

- `fix(nttp): -fsanitize ビルドで ct_parse_into の sub_offset が consteval エラーになるのを修正する（#180 の後続修正）` — `include/injamm/ct_parse.hpp` の `sub_offset` で `sub.data() == nullptr` とポインタ比較していたため、GCC 16.2.1 の `-fsanitize=address,undefined` 付きビルドではテンプレート引数由来のポインタ比較が定数式と見なされず、`test_no_exceptions.cpp` の NTTP `render` がコンパイルできなかった。`sub.empty()` による判定へ変更し、空の部分ビューは `tmpl.size()` をオフセットとして返すようにした（空ビューの再帰パースは何も処理しないため挙動は不変）。

- `perf(codegen): codegen_append_cased_view の 256B 以下 Raw 経路で中間 buf[256] コピーを省略する（#181）` — `codegen_helpers.hpp` の `codegen_append_cased_view` で、出力が `std::string` かつ `Raw == true` の 256B 以下でもスタック `buf[256]` を介さず `out.resize_and_overwrite` へ直接変換書き込みするようにした（`Buffer` が `std::string` 以外のカスタム sink は従来の `buf[256]` 経路を維持）。直接書き込みにより入出力同一バッファのエイリアシングが 256B 以下でも起こり得るため、`codegen_cased_view_aliases_string` ガードは `Raw`・サイズに関わらず `std::string` 全経路で適用し、エイリアス時は入力を複製してから追記する。計測（GCC 16.2.1、`-O3 -DNDEBUG -march=native -std=c++23`、`codegen_append_cased<true,true>` 直接実行、`out.clear()` 後 append、3 ラウンド中央値）: 8B 9.19→6.49 ns/op（約 1.4 倍）、32B 5.92→2.15 ns/op（約 2.8 倍）、128B 6.35→4.40 ns/op（約 1.4 倍）、256B 7.30→6.17 ns/op（約 1.18 倍）。`test_codegen/test_codegen_avx2.cpp` と `test_codegen/test_codegen_nosimd.cpp` に 256B 以下の SSO・ヒープ・部分 view Raw エイリアス回帰テストを追加。

- `perf(nttp): nttp_partial_bytecode_holder のネスト partial 昇格 O(P²) と prescan_partialdefs の重複走査を改善する（#180）` — `bytecode_compile.hpp` に `promote_nested_partials` を切り出し、登録件数 16 件以上では重複判定をローカル `std::unordered_set<std::string>` で O(1) 化（16 件未満は従来の線形探索を維持）。`bc_compiler::extract_partials` と `nttp_partial_bytecode_holder` で共用し、`push_back` による `partial_entries` 再確保で参照が無効化される問題も `shared_ptr` のローカル保持で解消。`prescan_partialdefs` が記録した本体範囲を `ct_parse_into` が再帰時の `source_offset` とともに二分探索で再利用して `constexpr_find_close_partialdef` の再走査を省略し、`ct_parse_into` の `{# ... #}` コメント探索も次の `{{` までに限定して partialdef 本文の不要走査を排除。計測（GCC 16.2.1、`-O3 -DNDEBUG -std=c++23`、`prescan_partialdefs`+`ct_parse_into` 直接実行、3 ラウンド中央値）: P=64/Body=2000 2,591,497→144,005 ns/op（約 18 倍）、P=16/Body=2000 225,106→36,683 ns/op（約 6.1 倍）、P=1/Body=100000 272,474→108,906 ns/op（約 2.5 倍）、`promote_nested_partials` P=256 148,941→22,649 ns/op（約 6.6 倍）。`tests/test_injamm_ct_part2b.cpp` に 16 件以上の登録で重複・local partial の登録順と検索結果が一致する回帰テストと、セクション内 partialdef の後続内容・コメント併用・`trim_blocks` の回帰テストを追加。

- `perf(vm): セクションフィルタの kept_count を O(1) 解析計算化し、非 stride フィルタを連続スライス走査する（#149）` — `bytecode_exec.hpp` の `kept_count` をフィルタ列の長さ変換（take/take_last/skip/skip_last/stride）から O(1) で計算するよう変更し、`compute_contiguous_window` で stride を含まないフィルタ列（reverse/join 含む任意の組み合わせ）を連続スライス `[lo, hi)` と走査方向へ畳み込むようにした。ベクタセクションのフィルタ付き実行を `INJAMM_NOINLINE` な `run_section_filtered_vec` に分離し、非 stride では `kept()` の線形スキャンを排除（stride 含有時は従来の `kept()` スキャンへフォールバック）。非フィルタ経路の I-cache 圧迫も回避。計測（GCC 16.2.1、`-O3 -DNDEBUG -march=native -std=c++26`、users=5000、best-of-7）: `take(5)` 5516.9→149.5 ns/op（約 37 倍）、`skip(4990)|take(5)` 15285.7→165.2 ns/op（約 93 倍）、`take_last(5)` 10920.6→164.6 ns/op（約 66 倍）、`skip_last(4995)` 9548.1→145.1 ns/op（約 66 倍）。`tests/test_injamm_part2e.cpp` に reverse/join/take/skip/take_last/skip_last/stride の単一・全ペア・代表トリプルを参照実装と突き合わせる VM 回帰テストを追加した。

- `perf(nttp): ベクタセクション内のネストドットパス参照を ct_hybrid_executor で静的展開する（#148）` — `ct_exec.hpp` の `ct_is_simple_section_ref` からドットキーの無条件拒否を外し（`this` / `this.` ガードは追加）、`ct_can_emit_vec_nested_static` で全階層が reflectable かつ `forward_iterable` / `runtime_field_accessible` でない通常構造体であることを検証したうえで、`ct_vec_body_one_resolvable`（`std::index_sequence` 畳み込み）と `ct_emit_vec_body_one` で `emit_var*` / `emit_litvar*` のネストパスを `ct_emit_nested_static` により静的展開するようにした。`forward_iterable` 中間階層や未解決キーは従来どおり VM にフォールバックする。計測（GCC 16.2.1、`-O3 -DNDEBUG -march=native -std=c++26`、`{{#orders}}[{{user.name}}:{{user.meta.code}}:{{total}}]{{/orders}}`）: orders=20 で NTTP 1843.6→456.3 ns/op（4.0 倍）、orders=200 で 18477.8→4929.2 ns/op（3.75 倍）、VM 比 4.2〜4.7 倍。`tests/test_injamm_nested_forward_iterable.cpp` にベクタセクション内ネストドットパスの VM/NTTP parity と `forward_iterable` 中間階層フォールバックの回帰テストを追加した。

- `perf(vm): 単純セクションの高速ディスパッチ対象から plain emit_var を含むボディを除外し Config テンプレートの回帰を解消する（#132）` — `bytecode_exec.hpp` の `is_section_simple_range` を `emit_literal` / `emit_litvar` / `emit_litvar_raw` のみに限定し、`emit_var` / `emit_var_raw` を含むボディは `execute_impl` の GCC computed-goto threaded dispatch にフォールバックするようにした。Config 相当（`{{#entries}}{{key}}={{value}}\n{{/entries}}`、10 entries、GCC 16.2.1 `-O3 -DNDEBUG -march=native -std=c++26`、2M iterations × 5 runs median）で 561.5→485〜490 ns/op（約 13% 改善）、`section_loop` 199.3→197.9〜198.2 ns/call・`section_loop_large` 44.8→44.7〜45.1 ns/elem を維持。`examples/benchmark.cpp` に Config 相当の `config_like` ケースを追加した。

- `fix(codegen): 1 パス upper/lower 変換で出力 std::string と入力 view が同じバッファを指す場合の string_view 無効化をガードする（#130）` — `codegen_append_cased_view` で、入力 `std::string_view` が出力 `std::string` の内部バッファと重なる場合（同一オブジェクト・部分 view・C 文字列ポインタを含む）を `std::less<char const*>` のアドレス範囲判定で検出し、入力を一時 `std::string` に複製してから追記するようにした。対象は 256B 超の `resize_and_overwrite` 経路（raw/escaped）と、256B 以下のエスケープ区切り追記ループ（`Raw == false`、`out.append` による SSO 遷移・再確保で入力が無効化され得る経路）。通常の生成コード（`out` とデータフィールドが別オブジェクト）では分岐コストのみで従来経路のまま。`test_codegen_avx2.cpp` と `test_codegen_nosimd.cpp` に same-object / 部分 string_view / `out.c_str()` 入力の raw/escaped・upper/lower、SSO 15B・ヒープ 100B・先頭エスケープの回帰テストを追加した。

- `test(ci): AVX2 有効ビルドでの 1 パス upper/lower 変換・HTML エスケープの 32B 境界テストを追加する（#129）` — `test_codegen/test_codegen_avx2.cpp` を追加し、`-mavx2`（MSVC は `/arch:AVX2`）でビルドする `test_codegen_avx2` ターゲットを x86 ホスト限定で CMake に登録、CI の `codegen (gcc)/(clang)` ビルド対象と `ctest -R 'codegen|ct_if'` に含めた。`codegen_copy_cased` の長さ 0〜257（15/16/17・31/32/33・63/64/65 境界）、`codegen_copy_cased_until_escape` の長さ 0〜66 と各境界付近のエスケープ位置、`codegen_append_cased` の raw/escaped・長さ 0〜300・32B 境界付近および 255〜257 のエスケープ位置を upper/lower 双方でスカラー参照実装と照合し、出力バッファ前後の 32B ガード領域も検証する。`test_until_escape` は非 ASCII バイトを含む入力と全 5 種のエスケープ文字を 63/64 位置まで網羅する。`test_codegen_avx2` はクロスコンパイル時に除外し、MSVC/clang-cl では `/arch:AVX2 /utf-8` を優先する。

- `perf(codegen): 1 パス upper/lower 変換の volatile 書き込みを x86 SIMD 有効時のテールのみに限定する（#128）` — `include/injamm/codegen_helpers.hpp` の `codegen_copy_cased` / `codegen_copy_cased_until_escape` で、`INJAMM_CODEGEN_DISABLE_SIMD` 時および非 x86 では全バイトが volatile 書き込みになっていたのを、`__AVX2__` / `__SSE2__` 有効時の SIMD テール（32B/16B 未満）のみ volatile にし、no-simd / 非 x86 は通常のスカラー書き込みへ変更した。さらに no-simd / 非 x86 の `codegen_copy_cased_until_escape` は `std::string_view::find_first_of` でエスケープ位置を先に探索し、変換コピーを自動ベクタ化可能な `codegen_copy_cased` に委譲するようにした。no-simd 計測（1 KiB、`-DINJAMM_CODEGEN_DISABLE_SIMD`、`-O3 -DNDEBUG`、3 回計測）: `codegen_copy_cased` は 547→44 ns/call（約 12 倍）、`codegen_copy_cased_until_escape`（エスケープなし）は入力パターンにより 405〜837→324 ns/call で安定、`codegen_append_cased<true, false>`（1 KiB、エスケープなし）は 559〜582→327〜332 ns/call。no-simd の既存境界・エスケープ・カスタム sink テストが pass。

- `fix: forward_iterable / set_like セクションのプロキシ参照要素を value_type の寿命拡張で安全化し回帰テストを追加する（#127）` — `include/injamm/bytecode_exec.hpp` の `set_like` / `forward_iterable` 分岐で `auto const& elem = *it;` としていた箇所を `elem_t const& elem = ...;` に変更し、要素型へ暗黙変換した一時オブジェクトの寿命をループ本体の間保持するようにした（`vector_like` 分岐と同じ安全化）。`std::vector<bool>` 等のプロキシ参照を返すレンジで `bc_executor` / ループ束縛がダングリング参照を読んでいた問題を修正。`tests/test_injamm_proxy_vec.cpp` に破棄時汚染を行う要素型で set_like（通常・reverse 一時経路・rbegin 経路・join・loop.index）と forward_iterable（通常・reverse・join・take・loop.index）の回帰テストを追加した。

- `docs/test: 単一パス前方レンジの #if/^ 真偽判定がカーソルを消費する制限を文書化し回帰テストを追加する（#126）` — `size()` / `empty()` を持たない単一パス前方レンジは `#if` / `^` / `#if !` の判定で `begin() != end()` を呼ぶため `begin()` を 1 回消費し、同じレンジを後続セクションで再走査すると `begin()` が 2 回呼ばれる（型により assert や先頭要素の読み飛ばしが起きる）ことを README / SYNTAX に明記。`tests/test_injamm_single_pass.cpp` に `{{#if sp}}{{#sp}}...` / `#if !sp` / `^sp` / 空レンジで `begin_calls == 2` になること、`size()` を持つレンジは判定に `size()` を使い `begin_calls == 1` で済むことを固定するテストを追加した（実装変更なし）。

- `test: ネストドットパス中間階層が forward_iterable + reflectable な型の VM/NTTP パリティテストを追加する（#125）` — `tests/test_injamm_nested_forward_iterable.cpp` を追加し、中間フィールドが iterable-only / vector_like の双方で reflectable な型について `{{iter.label}}` / `{{vec.label}}`、フィルタ付き（`upper`）、`#if` / セクション / 逆セクション、`.size` / 数値インデックス、存在しないキーの空出力、およびルート自身が forward_iterable の場合の空出力が VM / NTTP で一致することを固定した（実装変更なし）。

- `docs/bench: upper/lower 共通 SIMD 化（#94）のベンチ数値と SSE2 単独・NEON 実機検証結果を記録する（#123）` — 1 KiB / 4 KiB の ASCII 混在文字列に対する in-place の `upper`/`lower` 交互変換（`simd_to_upper` + `simd_to_lower` を 1 回ずつ、`-O3 -DNDEBUG`）で計測。SSE2 単独ビルド（`__SSE2__` のみ、AVX2 未定義）は 1 KiB 78 ns/call（スカラー 944 ns/call、約 12 倍）・4 KiB 300 ns/call（スカラー 3690 ns/call、約 12 倍）、AVX2 ビルドは 1 KiB 45 ns/call（スカラー 933 ns/call、約 21 倍）・4 KiB 140 ns/call（スカラー 3689 ns/call、約 26 倍）。VM の 1 KiB `{{name | upper}}` レンダリングは SSE2 で escaped 265 ns/call・raw 115 ns/call、AVX2 で escaped 110 ns/call・raw 86 ns/call。`-mno-avx2` でビルドした SSE2 単独検査（長さ 0〜130 の全 256 バイトパターン・長さ 0〜70 の ASCII 混在パターン、`simd_to_upper` / `simd_to_lower` をスカラー参照と比較）と AVX2 検査がいずれも PASS。NEON 経路は CI の `build-arm64` ジョブ（`ubuntu-24.04-arm` 実機ランナー、`__ARM_NEON` 既定有効）で既存の境界長・非 ASCII テストを含む `ctest` が成功していることを確認した。コード変更なし（検証結果の記録と README の SIMD 対応アーキテクチャ記述のみ）。

- `test: 否定＋フィルタ条件（!x | filter）の .bc 往復・operand3 検証・空白表記の VM/NTTP パリティテストを追加する（#122）` — `emit_if_filtered` の否定フラグ（`operand3`）が else あり・なし両方で stream / span の `.bc` 保存・読み込み後も保持され、ロード後のレンダリング結果が `NO` / `YES`（else なしは `""` / `YES`）になることを固定。`operand3 > 1` を else あり・なしの両方で `syntax_error` として拒否すること、`! age` / `!  age` / `!age|eq(25)` / タブ区切りなどの空白表記が VM / NTTP で一致することを `tests/test_injamm_if_filter_negation.cpp` に追加した（実行時コードの変更なし）。

- `refactor(codegen): 制御通知要否解析を bc_opcode 全網羅のテンプレート実体化にし、新 opcode 追加時の解析漏れをコンパイルエラー化する（#121）` — `util/injamm_codegen.cpp` の `instruction_effects` を `instruction_effects_for<bc::opcode>` の `if constexpr` 列へ展開し、`halt` までの全 opcode をハンドラ表としてテンプレート実体化するようにした。新 opcode を `halt` 前に追加して解析側の分岐を更新し忘れると、`static_assert`（「新しい bc_opcode が追加されました…」）でコンパイルできない。`bytecode_fwd.hpp` の `bc_opcode` 定義に追加時の注意コメントを明記。生成コード・既存挙動の変更なし。

- `fix(codegen): Glaze 有効/無効で非 reflectable アグリゲート構造体の value_empty 判定を一致させる（#120）` — `codegen_helpers.hpp` の `value_empty` が Glaze 有効時は `ct_glz_reflectable` のみを構造体判定にしていたため、`glz::specified` 等で reflectable でないアグリゲート構造体が Glaze 有効時は空（`true`）、Glaze 無効時は非空（`false`）と食い違っていた。アグリゲート構造体の非空判定を Glaze 有無の共通分岐に統一し、Glaze 有効時は `ct_glz_reflectable` 分岐も維持して明示 `glz::meta` を持つ非アグリゲート reflectable 構造体の非空判定を保持した。`test_codegen_live.cpp` と `test_codegen_noglaze.cpp` にそれぞれ `static_assert` を追加し、両構成で非空になることと非アグリゲート reflectable 型の回帰がないことを固定。README / SYNTAX に AOT の構造体真偽規則を明記。

- `fix: コメント形の VM/NTTP parity を検証し、VM のコメント処理を 1 パス化して trim_blocks / lstrip_blocks / 未閉鎖コメントを統一する（#119）` — `{{! ... }}` / `{{~! ... ~}}` / `{{ ! ... }}` / 複数行コメント / ネストした `{{ }}` を含むコメント / 未閉鎖コメント / `{# ... #}` の VM / NTTP parity テストを追加。VM の `strip_bang_comments` 前処理を廃止し、`compile_body_impl` と `skip_to_else_or_end` で CT パーサと同じ 1 パス処理を行うようにした（`find_comment_bang` / `find_bang_comment_end` を `parse.hpp` に共通化）。これにより `trim_blocks=true` のコメント直後改行（LF / CRLF / CR）除去、`trim_blocks + lstrip_blocks` 併用時のコメント直前インデント保持、未閉鎖 `{{!` 後の通常タグ展開が VM / NTTP で一致し、コメント除去後も `source_map` によるエラー位置逆変換が一致する。`{{ ~! c ~ }}` 等の先頭空白付きコメントも許容し、改行を先頭に置く形式のみ同一 `unknown_key`・同一位置になること、`{{#name}}hi` 未閉鎖エラーは `unexpected_end` の位置一致を固定。また `transform_exists_sections` / `find_toplevel_else` と `ct_parse.hpp` でも共通の `find_bang_comment_end` を使い、コメント内や未閉鎖コメント直後の `{{#exists}}` / `{{/exists}}` / `{{else}}` / チルダタグが VM / NTTP で一致するようにした。README.md / SYNTAX.md / CHANGELOG.md を更新。

- `perf(nttp): string_pool 容量計測の dry-run を軽量カウンタ方式へ置き換え、LitN/partial 膨張の回帰テストを追加する（#118）` — `bytecode_ct_compile.hpp` の `ct_measure_bytecode` が動的 `vector` に命令列・var_ref・文字列プールを実体化してコンパイルを二重実行していたのを、容量（pool 長・literal 数）だけを数える軽量ビルダに置き換えた。`compile_chunk_range` 本体は共有したままなので計測結果は一致する。コンパイル時間計測（GCC `-O0 -fsyntax-only`）: 5900B テンプレート 4.37→4.20s（ピーク RSS 726→704MB）、`repeat(1500)` テンプレート 2.93→2.90s（584→577MB）。LitN 多数リテラル（16 個の定数畳み込み）と partial 本文での `repeat(1200)` によるプール膨張（`render_partial` / full render / VM 比較）の回帰テストを追加した。

- `test/docs: 実行時 from_chars と定数経路の subnormal（非正規化数）扱いを VM/NTTP/AOT で検証する（#117）` — 最小非正規化数（`5e-324` / `4.9406564584124654e-324`）、アンダーフロー境界（`2.4703282292062327e-324` 拒否、ちょうどの `min_sub / 2` は偶数丸めで拒否、負側 `-2.4703282292062327e-324` 拒否）/丸め上がり境界（`2.4703282292062328e-324` と負側）、最大非正規化数・最小正規化数境界、負の非正規化数を対象に、`parse_float_strict`（実行時 `from_chars` 経路）と `parse_float_strict_exact`（NTTP 定数評価経路）の受理・ビット一致を直接検証し、`parse_float_strict` の consteval 分岐を `static_assert` で確認した。VM / NTTP / AOT の比較結果（`==` / `!=`、文字列 LHS と数値 RHS の比較を含む）を明示期待値で固定。既存実装に食い違いはなく、README / SYNTAX に subnormal の扱いを明記した（実行時コードの変更なし）。

- `test/docs: reflectable struct セクションと iterable+reflectable 型の優先順位を VM/NTTP/AOT で検証・明文化する（#116）` — 異種フィールド（string/int/bool/double）と空の reflectable struct、`loop.key` / `loop.index` / `loop.size`、`continue` / `break`、`take` / `skip` / `take_last` / `skip_last` / `reverse` / `join` の VM / NTTP parity テストと AOT live テストを追加した。`begin()`/`end()` を持つ iterable かつ reflectable な型（`forward_iterable` と `vector_like` の両方）で、VM / NTTP / AOT が構造体フィールドではなく iterable 要素を優先することを明示期待値で固定。AOT の `loop.key` 拒否を reflectable struct でも回帰テスト化し、README / SYNTAX に構造体フィールド反復の `loop.key`、空構造体の真偽、iterable 優先規則を明記した（実行時コードの変更なし）。

- `perf(vm): engine::render の last_size_ 更新を間引き専用キャッシュラインに分離する（#115）` — `engine<T>::last_size_` を `alignas(64)` にし、複数スレッドで同一 `engine` を共有したときの `bc_` 読み取りとの false sharing を回避した。`render()` は前回出力サイズを reserve ヒントとして使い、出力サイズが増加したときは即時、減少したときは 25% を超えるときだけ `last_size_` を更新して共有キャッシュラインへの毎回の書き込みを抑える。キャッシュラインは 64B 分離（Apple Silicon 等の 128B ラインでは部分的に同居し得る）。単一スレッドのベンチマークで有意な退行がないこと、複数スレッド共有レンダリングのマイクロベンチで false sharing 改善とパリティ・サイズ境界テストを確認。ヒントのコピー/ムーブ引継ぎ挙動は維持。

- `perf(filters): フィルタチェーンの代数簡約・順序入替を行う（#5）` — `bytecode.hpp` に `optimize_filter_chain_arrays` / `optimize_filter_chain` を追加し、VM コンパイラ（AOT も同経路）と NTTP の `resolve_field_indices` で共通適用する。連続する `upper`/`lower` は最後の 1 つに集約（`upper|lower→lower` 等）、引数が同じ `trim`/`ltrim`/`rtrim` は 1 回の `trim` に統合（`ltrim|rtrim→trim` 等）、`upper`/`lower` は可換なフィルタ（`left`/`right`/`center`/`truncate`/`substr`/`repeat` と引数なし `trim` 系）の前へ移動し（`left(10)|upper→upper|left(10)`）、簡約後に残った大文字小文字変換は縮退系フィルタ（`truncate`/`substr`/引数なし `trim` 系/`repeat(0以下)`）の後ろへ戻して長文の無駄な変換を避ける。`order_count` とフィルタ総数の整合・上限を検証してから適用する。さらに隣接する `trim | left(n)` を `trim_left`、`numify | precision(p)` を `numify_precision` の 1 命令へ結合する（`string_filter` enum 末尾にコンパイラ専用 kind を追加し、v7 形式は維持。既存 v7 `.bc` はそのまま読め、結合 kind を含む新 `.bc` は旧リーダーで `syntax_error` になる）。5 フィルタ上限や未知フィルタのエラーは最適化前のパース時に従来どおり判定し、フィルタ順序メタデータも同時に整合させる。VM/NTTP のパリティ、結合種・`.bc` ラウンドトリップ・AOT 生成コードの検証テストを追加。

- `perf(nttp): 単一 upper/lower 文字列フィルタをコンパイル時アンロール・1 パス直接出力する（#112）` — `ct_exec.hpp` に `ct_filter_chain_end` / `ct_is_unrollable_var_ref` / `ct_is_unrollable_filter_chain` を追加し、`resolve_filtered`（単一・非ドット・非 `.size`・非引用リテラル・`section_op_count == 0`）→ `filter_string(upper|lower)` → `emit_filtered[_raw]` を `ct_is_unrollable` / `ct_is_hybrid_eligible` で許可した。`ct_string_field_mask<T>()` とフラットな `consteval` ループ `ct_all_filters_one_pass<Data, T>()` で対象フィールドが `std::string` / `std::string_view` であることを判定し、`ct_append_case_raw<Upper>`（`std::string::resize_and_overwrite`）と `ct_append_case_escaped<Upper>`（64B 以下はスタック上で変換・HTML 特殊文字検査を 1 パス同時実行、特殊文字なしは 1 回 append、エンティティは小文字のまま保持）で直接出力する。`ct_straight_step` / `ct_hybrid_step` から `ct_emit_filtered_chain` を呼び、`ct_executor::run_into` / `ct_hybrid_executor::run_into_no_vm` の戻り値を `expected<void>` に統一。`ct_can_unroll_nttp` / `ct_can_hybrid_nttp` は `if constexpr` で `ct_all_filters_one_pass` を短絡評価する。`examples/benchmark.cpp` 計測（GCC `-march=native`、main vs branch）で `ct_render` 71〜75→29.3 ns/call（約 2.5 倍）。エスケープ/raw/100B 超/`string_view`/空文字/ハイブリッド/非対象フォールバックの回帰テストを追加。

- `perf(codegen): 単一 upper/lower フィルタの直接 1 パス出力融合により _filtered バッファを排除する（#107）` — `util/injamm_codegen.cpp` に peephole 融合（`is_fusable_cased_filter` / `try_emit_fused_cased_filter`）を追加し、`resolve_filtered`（単一・非 size/literal/special/loop.parent）→ `filter_string(upper|lower)` → `emit_filtered[_raw]` を `codegen_append_cased<Upper, Raw>(out, <acc>);` へ置換するようにした。`uses_filtered` は融合対象トリプレットを除外し不要な `_filtered` 宣言を抑止。`codegen_helpers.hpp` に 1 パス変換＋HTML 特殊文字検出（AVX2 32B + SSE2 16B テール + スカラー）を行う `codegen_append_cased` / `codegen_copy_cased` / `codegen_copy_cased_until_escape` を追加し、256B 以下はスタックバッファ、256B 超は `std::string::resize_and_overwrite` で直接追記する。`INJAMM_CODEGEN_DISABLE_SIMD` / カスタム sink / optional / 非文字列型は従来とバイト単位で一致するフォールバックを維持。`examples/codegen_bench/render_b.hpp` を再生成し、live / no-simd 回帰テストを追加。

- `perf(vm): ベクタセクションで bc_executor を再利用し section_op 省略・単純ボディ高速ディスパッチを行う（#106）` — `bytecode_exec.hpp` の `bc_executor` の現在値保持を `T const*` + `set_value` に変更し、ベクタセクションの子 executor をループ外で 1 度だけ構築して再利用するようにした。`field.empty()` の早期リターン、`section_op_count == 0` 専用の高速ループ（`fold_section_ops` / `kept_count` / `kept` / `join_scratch` を省略）、ループ不変の `bind_loop_elem` 項目をループ外へ括り出し、直線ボディ（`emit_literal` / `emit_var*` / `emit_litvar*` のみ）向けに `execute_section_simple_range` を追加して `execute_impl` の分岐 switch を経由しないようにした。`examples/benchmark.cpp` 計測で `section_loop` 217→198〜217 ns/call（回によって幅あり）、`section_loop_large` 49.6→44.5 ns/elem、`root_loop` 52→48 ns/elem（約 9〜13% 改善）。

- `perf(nttp): ct_span_end / ct_is_hybrid_eligible を修正し、単純ベクタセクションをコンパイル時アンロールする（#105）` — `ct_span_end` の深さデクリメント順を修正し、`ct_is_hybrid_eligible` が直線命令と「直列ボディの単純な `emit_section`（else・セクション演算・ネスト・フィルタなし）」のみのテンプレートを受理してブロック本体を走査スキップするようにした。直線変数の参照検証は `emit_var*` / `emit_litvar*` 共通化し、未使用の壊れた partialdef や `forward_iterable` / `runtime_field_accessible` な型は VM にフォールバックする。`ct_hybrid_step` で対象フィールドがベクタ型かつ要素型の各フィールドを `glz::reflect` からコンパイル時解決できるセクションを直接ループ展開し、全ブロックがアンロール可能な場合は `bc_executor` を構築しない `run_no_vm` / `run_into_no_vm` を使用（OOM 捕捉も VM と揃える）。`examples/benchmark.cpp` 計測で `struct_context` 46.2→16.0 µs/call、`bind_context` 44.3→15.9 µs/call（約 2.8 倍）。ベクタセクションの直列展開・`{{this}}`・エスケープ/raw・ルートフォールバック・エラー伝播・除外条件の回帰テストを追加。

- `fix: 単一パス forward_iterable を事前走査・再走査せずストリーミングし、非対応セクションフィルタを type_mismatch エラーにする` — `injamm::detail::is_single_pass_range_v<T>`（既定 `false`）を追加し、`forward_iterable` のうち `begin()` を複数回呼べない型（`injamm-sqlite3` の `sqlite3_result` 等）を型側で特殊化できるようにした。VM `do_section` の `forward_iterable` 分岐は、単一パス型で `size()` 計測のための `begin()` 再走査や逆順用イテレータの実体化を行わず、取得済みイテレータ 1 本で前方ストリーミングする（`take` / `skip` / `stride` / `join` は先頭基準で適用し、`take` 上限到達後は次要素を先読みせず終了、`size()` があれば `loop.size` にも反映）。`reverse` / `take_last` / `skip_last` は末尾や再走査が必要なため、`begin()` を消費する前に `type_mismatch`（"single-pass range does not support reverse/take_last/skip_last"）を返す。`size()` を持たない単一パスレンジの `.size` 参照は、直接参照・セクション/逆セクション・フィルタ・`#if` 真偽/比較左右辺・ループ束縛経由のすべてで `type_mismatch` を返し（`error_ctx.position` は参照位置）、カーソルを消費しない。単一パス型は `ct_is_vector_like` / `ct_is_map_like` / `ct_is_set_like`（AOT の `codegen_*_like` も）から除外し、`size()` を持っていても単一パス保護を素通りしないようにした。単一パス型の `#if` 真偽評価（`eval_var_truthy`）と `do_inverted` / `eval_binding_truthy` に `empty()` → `size()` → `begin() != end()` の優先順を揃えて追加し（`eval_binding_truthy` は `sub.empty()` でもコンテナ要素自身の真偽を評価）、比較 RHS の明示 `root.X.size` は値側へフォールバックしないよう `is_explicit_root` を設定した。AOT `codegen_helpers.hpp` の `value_empty` / `value_size` も同じ優先順・`!=` 比較・イテレータ/センチネル分離宣言に統一し、異型センチネル型レンジでもコンパイルできるようにした。単一パスレンジの 1 回走査・前方フィルタ・先読み抑制・逆セクション・`.size` 全経路拒否・`size()` 持ち単一パスレンジの回帰テストを追加し、README / SYNTAX に単一パスレンジの制限（VM 経路のみ対応、NTTP/AOT 非対応）を追記。

- `perf(nttp): コンパイル時にネストしたドットパスを静的解決して直接フィールドアクセスする（#100）` — `ct_exec.hpp` の `ct_emit_var` で、ドット区切りパスを全階層とも `glz::reflect` のキーからコンパイル時解決できる場合は `glz_get_field<I>` の再帰による直接アクセスへ展開するようにした。途中に非反射型・未知のキー・ベクタインデックス等を含む場合は従来の `ct_for_each_field` 動的探索へフォールバックする。`examples/benchmark.cpp` の計測で NTTP `nested_2level` 52.8→34〜36 ns/call、`nested_3level` 22.2→11.0 ns/call に改善。未知キー空出力・エスケープ/raw の NTTP 回帰テストを追加。

- `perf(filters): VM/NTTP の upper / lower フィルタに AOT と同じ SIMD 実装を適用する（#94）` — AVX2（32B ループ + SSE2 16B テール）/ SSE2 / NEON の ASCII 大文字小文字変換を `include/injamm/detail/simd_case.hpp` に共通ヘルパとして切り出し、`filters.hpp` の `apply_string_filter` が `if !consteval` の実行時のみ SIMD 版を使うようにした（constexpr 評価は従来のスカラー処理を維持）。`codegen_helpers.hpp` の重複実装も共通ヘルパ呼び出しに統合し、`INJAMM_CODEGEN_DISABLE_SIMD` 時のスカラーフォールバックは維持。長さ 0〜70 の ASCII 混在・全 256 バイト境界・非 ASCII 混在の VM 回帰テスト、長文字列の constexpr/NTTP テスト、no-simd の upper/lower テストを追加。

- `fix: VM の #if 否定とフィルタ併用 (!x | filter) が NTTP と結果不一致だった問題を修正する（#96）` — VM の `compile_if` が `!x | filter` を否定前の文字列ごと変数キーとして解決していたため、フィルタ結果を否定せず常に真寄りになっていた。`!` を除去したキーで `resolve_filtered` → フィルタ列を発行し、`emit_if_filtered` の `operand3` に否定フラグ（0/1）を追加して実行時・AOT 生成コード・v7 `.bc` 検証のいずれもフィルタ適用結果の否定で分岐するようにした（NTTP と同一規則）。VM / AOT live の `!age | eq(25)`（else あり・なし）と `!name | upper` のパリティ回帰テストを追加。`SYNTAX.md` 6.4 / 6.5 に否定＋フィルタの仕様を追記。

- `perf(codegen): 制御通知が不要なセクションで control_slot 初期化・分岐チェック・エラー伝播を省略する（#93）` — `util/injamm_codegen.cpp` にセクションごとの制御通知要否（break / continue / 実行時エラー）の静的解析を追加し、不要な `_loop_control` 宣言・反復ごとのゼロ初期化・`break_requested`/`continue_requested`/`failed` 分岐を生成しないようにした。エラー要否は `resolve_filtered`（format / 未解決 `loop.*`）、`filter_int`（mod/div）、`emit_var_size`、`call_partial` を partial 本体まで再帰解析して判定し、エラーを返し得ない partial 呼び出しは expected チェックを省略する。partial 本体の break/continue と `emit_at_section` / `emit_at_inverted` の入れ子も正しく伝播・スタック管理する。逆セクションの不要なエラー伝播と reflectable セクションの不要な `_stop` 変数も省略。既存の AOT live パリティテストで検証し、CLI 生成パターン回帰テスト（安全ループ・break/continue/エラー・partial・`emit_at_section`/`emit_at_inverted`）を追加。`examples/codegen_bench` の生成ヘッダを再生成。

- `perf(codegen): INJAMM_CODEGEN_HAS_GLAZE 時に浮動小数点出力で glz::to_chars (zmij) を使用する（#92）` — `codegen_helpers.hpp` の `append_number` で float/double を Glaze 有効時は `glz::to_chars` で出力し、VM / NTTP (`bytecode_exec.hpp`) と同じ zmij 実装・出力形式に統一した。Glaze 非依存ビルド（`INJAMM_CODEGEN_HAS_GLAZE == 0`）と `long double` は従来の `std::to_chars` / `snprintf` フォールバックを維持。有限値・非有限値（NaN/-inf は `null`）の直接テスト、Glaze 非依存フォールバックテスト、AOT の浮動小数点出力パリティ live テストを追加。

- `perf(escape): SIMD HTML エスケープのチャンク append を安全区間で一括化しマスク再走査と短文字列フォールバックを改善（#91）` — `escape.hpp` の AVX2 / SSE2 / NEON 実装を共通のチャンク走査ヘルパに集約し、特殊文字のない区間は `safe` に溜めて特殊文字または文字列終端で 1 回だけ append するようにした。`mask != 0` では `std::countr_zero` と `mask &= mask - 1` で特殊文字 bit のみ処理し、同じチャンクの線形再走査を廃止。AVX2 で残り 16〜31 バイトは SSE2 16B チェックへフォールスルーし、ヘルパは強制インライン化して空文字列の早期リターンも追加した。長さ 0〜130 の plain / 全特殊文字 / 境界ペア、既存出力バッファへの追記、constexpr 評価の回帰テストと no-exceptions の長い混在文字列テストを追加。

- `fix: AOT codegen が同名の local / 非 local partial を名前ディスパッチで誤解決し、公開 render_partial から local partial を呼べてしまう問題を修正する（#79）` — `emit_partial_dispatch` の内部実装を partial 本体ノードのインデックスによる `if constexpr` ディスパッチに変更し、親 bytecode の `call_partial` オペランドを親ごとのローカルテーブルからノード ID へ解決するようにした（ネスト partial / 外部 partial 内の子テーブル index も正しく解決）。公開 `render_partial<"name">` / prefix 付き partial API はルートの `!local` 先頭一致エントリのみ名前解決し、local partial は `unknown_key` を返す。先頭一致が未コンパイル null の場合は VM の名前指定 render と同じく `syntax_error` を返し、生成 API の未使用引数に `[[maybe_unused]]` を付与。同名 local / 非 local、local / 外部 partial、外部 partial のネスト partial、partial 内ネスト local partial、null 重複プレースホルダの AOT live 回帰テストと public API の挙動検証を追加。AOT がインデックスディスパッチになったため v7 `.bc` の partial 名重複拒否（#44）を撤廃し、loader 回帰テストと README / SYNTAX を更新。

- `fix: #if の論理和 || をフィルタ区切りと誤認しフィルタ上限を誤検出する問題を修正する（#62）` — `parse.hpp` の `split_by_pipe` に `#if` 専用の `allow_logical_or` フラグを追加し、VM の `compile_if` と NTTP の `#if` 解析でのみ連続する `||` をフィルタ区切りとして扱わないようにした。VM の論理式判定はフィルタ部を除いた条件式部分で行い、論理式のフィルタは構文検証のみ行って評価時は適用しない（VM/NTTP 共通）。`||` + 3〜4フィルタや偽オペランドとの論理和が `too many filters` と誤検出されないこと、5フィルタは引き続き `too many filters` になること、論理式内の未知フィルタが `unknown_filter` になることを VM/NTTP パリティ回帰テストで確認。

- `test: codegen のフィルタチェーン5個超拒否・4個正常の回帰テストを追加（#61）` — `test_codegen_badbc` に変数・raw 変数・if・セクションの5フィルタ超過で `injamm_codegen` が非ゼロ終了すること、4フィルタで正常に生成できることを確認する CLI ケースを追加。

- `fix: SYNTAX.md / README の bare コンテナ例と {{root}} 単体の出力仕様を実装に合わせる（#52）` — bare vector 例のセクションキーを `{{#this}}` / `{{#items}}` から実際に反復される `{{#.}}`（close は `{{/.}}`）へ修正し、`this` やフィールド名では bare コンテナが反復されないことを明記。`{{root}}` 単体は文字列・`serializable_v` のスカラーのみ出力し、構造体・コンテナでは空出力になる仕様へドキュメントを修正（README の構文表にも反映）。あわせて AOT の `{{root}}` 生成を VM/NTTP と同一規則の `codegen_emit_root_value` に統一し、構造体・コンテナでは空出力にした。修正後の例を VM / NTTP 回帰テストと AOT live テストで固定。

- `fix: CT パーサの深いネストで find_section_close が配列外参照を起こす問題を修正する（#51）` — `ct_parse.hpp` の `find_section_close` の深さ上限を VM と同じ 256（自分自身を含む）にし、上限超過時は `keys[depth]` を参照せず `syntax_error` "nesting too deep" をタグ終端位置で設定して探索を中止するようにした。`ct_parse_into` の深さ超過も例外ではなく `parse_error` へ変換し、パースエラー確定後は再帰展開を打ち切る。VM と同じエラーコード・メッセージ・位置を返す深さ 257/260 の NTTP 回帰テストと、`ct_parse_into` 直接の深さ超過エラーテストを追加し、README の `-fno-exceptions` 制約記述を更新。

- `fix: if の比較演算子検出が RHS 文字列リテラル内の演算子を優先し誤判定する問題を修正する（#49）` — `parse.hpp` に引用符内とエスケープを無視して最左位置の比較演算子を検出する `find_compare_operator` と、論理演算子用の `find_unquoted` を追加。VM (`bytecode_compile.hpp`) と NTTP (`bytecode_ct_compile.hpp`) の比較・論理式解析をこれに統一し、`{{#if s < "a==b"}}` や `{{#if s == "a||b"}}` が正しく評価されるようにした。あわせて文字列同士の `<` / `<=` / `>` / `>=` を辞書順比較として VM / NTTP / AOT 共通で実装した。VM / NTTP 回帰テストと AOT live テストを追加。レビュー指摘により、束縛変数 LHS の文字列大小比較（`bytecode_exec.hpp` の `cmp_binding`）と、NTTP の文字列リテラル RHS に `root.` 接頭辞が含まれる場合に `strip_root` で削られる既存問題（#87）も修正した。

- `fix: AOT の cg_truthy / value_empty が struct・unique_ptr の真偽を VM と逆に評価する問題を修正する（#48）` — `codegen_helpers.hpp` の `value_empty` と生成コードの `cg_truthy` を VM の `eval_var_truthy` / `do_inverted` と同じ型分類に統一。vector/map/set を `codegen_vector_like` / `codegen_map_like` / `codegen_set_like` で判定し、reflectable struct は `if` 偽・inverted 非空、unique_ptr など未対応型は `if` 偽・inverted 空とする。Glaze 非依存ビルドでは通常のアグリゲート構造体を非空扱いにし、重複する非 constexpr `to_sv` を削除して `value_empty` の定数式評価を維持。`cg_truthy` に unsupported string ガードと `codegen_c_string_pointer_v` を適用。live テストに struct・unique_ptr・forward_list の `#if` / `^` と no-glaze の constexpr / 直接ヘルパ検証を追加。

- `fix: AOT 生成コードが mod(0)/div(0)/不正 format のエラーを握り潰し VM と結果が分岐する問題を修正する（#47）` — `codegen_helpers.hpp` の `filter_int_mod` / `filter_int_div` / `codegen_load_filtered_formatted` を `std::expected<void, error_ctx>` 返却に変更し、VM と同じ `division_by_zero` / `invalid_format` を返すよう修正（no-glaze の `format` は例外有無に関らず事前書式検証で `invalid_format` を返し、`const char*` にも対応）。`util/injamm_codegen.cpp` はフィルタ呼び出しのエラーを制御チャネル経由で伝播し、不正 format のエラーを握り潰さない。`test_codegen_nosimd` / `test_codegen_noglaze` の直接テストと、mod(0)・div(0)・format(".2z")・セクション else 内・`const char*` format の live テストを追加。

- `fix: AOT の truncate(-n) ヘルパが負値ガードなしで size_t に変換し erase 例外/abort を起こす問題を修正する（#46）` — `codegen_helpers.hpp` の `filter_truncate` 先頭で `max_len < 0` のとき `s.clear()` して返すよう VM（`filters.hpp`）と統一。AOT 直接ヘルパテストと `{{name | truncate(-1)}}` の live テストを追加。

- `fix: AOT codegen が reflectable struct のセクション {{#sub}} で .begin()/.end() を生成しコンパイル不能になる問題を修正する（#45）` — `codegen_helpers.hpp` に `codegen_reflectable_section_v`、`util/injamm_codegen.cpp` に `emit_reflectable_section` を追加し、Glaze の `glz::reflect` / `glz_prepare_fields` / `glz_field_at` で公開フィールドを順に実行するよう VM の `run_section_on_field`（`ct_glz_reflectable` 分岐）と統一。VM 側の reflectable struct 分岐にも join バッファリングと break/continue 制御を追加して AOT と揃え、Glaze 非依存ビルドでは生成コードに reflectable 分岐を出力しないよう `#if INJAMM_CODEGEN_HAS_GLAZE` で保護。live テストに基本列挙・loop.index・reverse・join・break を追加。

- `fix: bytecode_io の検証漏れで不正 .bc から AOT 生成コードのコンパイル失敗・VM との出力分岐が起きる問題を修正する（#44）` — `bytecode_io.hpp` の検証に以下を追加: `is_size_ref` と `this` / `binding_first` の矛盾を拒否、`emit_at_section` / `emit_at_inverted` の `emit_else` と operand3 を拒否、`resolve_filtered` を伴わない単独の `emit_filtered` / `emit_filtered_raw` / `emit_if_filtered` を拒否、`is_simple=true` で高速パスと通常パスが分岐する `this_` / 非明示 root fallback を拒否、partial 名の重複を拒否、int64/uint64 比較リテラルの先頭ゼロを拒否。コンパイラ側も `this_` / 非明示 root fallback を含む場合は `is_simple=false` を設定するよう整合させた。partial 名重複は v7 `.bc` の一意性契約として README に明記（#42 の同名 local/非 local 共存テンプレートは `.bc` 保存・読込対象外、#79 で解消予定）。各ケースの loader 回帰テスト（`test_injamm_part2c`）と CLI 不正 .bc テスト（`test_codegen_badbc`）を追加し、README の検証仕様を更新。

- `fix: AOT フィルタヘルパの上限・VM との挙動差を解消する（#43）` — `codegen_helpers.hpp` の `filter_repeat` に VM と同じ上限 10000、`filter_indent` に上限 1000 を追加。`filter_float_round` の負精度を VM と同じく 0 にクランプし、巨大有限値でも固定小数出力にフォールバックするよう統一した（precision の `to_chars` 失敗検査、pad/zerofill/left/right/center の幅上限、substr の境界処理は既存の VM 準拠実装を維持）。AOT 直接ヘルパテストと巨大 precision / repeat / pad / indent の live テストを追加。

- `fix: local partial が {{> name}} で参照できてしまう問題を修正する（#42）` — VM の `compile_body_impl` と CT の `ct_parse_into` の `{{> name}}` 検索に `!local` 条件を追加し、`{{#partialdef name local}}` / `now local` を `{{> name}}` から参照すると `unknown_key` を返すようにした（従来は参照できていたテンプレートがエラーになる挙動変更）。あわせて VM の partial 本体格納を名前検索から登録インデックス直接指定に修正し、同名の local / 非 local / 外部 partial が共存しても本体が上書きされないようにした。VM/NTTP 回帰テストと SYNTAX の local 説明を更新。

- `fix: NTTP が {{~! comment ~}} 形式のコメントを除去できず unknown_key になる問題を修正する（#41）` — `ct_parse.hpp` に `find_comment_bang` を追加し、チルダ・空白を除いてから `!` コメント判定するよう修正（`{{~! c ~}}` / `{{~! c}}` / `{{! c ~}}` / `{{ ! c }}`）。`find_section_close` のコメントスキップも同様に更新し、VM/NTTP クロステストを追加。

- `fix: シリアライズ済みバイトコードの未コンパイル partial を render(value, name) すると null 参照で abort する問題を修正する（#40）` — `engine.hpp` の名前指定 `render(value, partial_name)` / sink 版で `partial_entry::bc == nullptr` を検出し、null デリファレンスせず `syntax_error` を返すようにした。未参照の null partial を含む `.bc` を読み込んで名前指定 render する回帰テストを追加。

- `fix: NTTP の {{#exists x}}...{{/exists}} が mismatched closing tag になる問題を修正する（#38）` — `ct_parse.hpp` の `find_section_close` に exists セクション判定を追加し、`{{#exists var}}` / `{{^exists var}}` の閉じタグを VM と同じく `{{/exists}}`（および基礎キー `{{/var}}`）で受け付けるようにした。`{{/exists var}}` は VM と同様にエラーとなる。VM/NTTP クロステストと既存テストを更新。

- `fix: NTTP の固定長 string_pool が定数畳み込み結果を保持できず repeat などでコンパイル失敗する問題を修正する（#37）` — `bytecode_ct_compile.hpp` でコンパイルを動的領域により dry-run 計測（`ct_measure_bytecode`）し、実際の文字列プール長とリテラル数から `ct_bytecode<N, PoolN, LitN>` の容量を決定するようにした。テンプレート長の4倍を超える `repeat` や HTML エスケープ膨張でも NTTP が配列外書き込みせず、VM と一致する結果を返す。`ct_exec.hpp` のテンプレート型推論を新シグネチャへ追随させ、repeat によるプール拡張の VM/NTTP クロステストを追加。

- `fix: NTTP の @var 展開が再帰展開・循環検出・未定義エラー・partialdef 連携を実装していない問題を修正する（#36）` — `detail/nttp_data.hpp` の constexpr 展開器を VM の `expand_vars_in_template` / `expand_var_refs_cycle_safe` と同じ規則に統一し、タグ内のみの展開・値の再帰展開・循環参照の `syntax_error`・未定義キーの `unknown_key`・空文字値の有効扱い・`partialdef` 事前スキャンに対応。NTTP の @var レンダリングでも `nttp_partial_bytecode_holder` を使い `{{#partialdef}}` と併用可能にした。VM / NTTP クロスチェック回帰テストと FrozenString 再帰展開テストを追加し、README / SYNTAX に NTTP の挙動を明記。

- `fix: pluralize が数値の先頭だけを解釈して小数や末尾ゴミを 1 と誤判定する問題を修正する（#35）` — VM/NTTP (`filters.hpp`) と AOT (`codegen_helpers.hpp`) の `pluralize` で `parse_int_strict` / `parse_float_strict` を使い全体が整数・小数として解釈できる場合のみ置換するよう統一。小数は 1 以外なら複数形、`1abc` / `inf` / `nan` などの非数値はそのまま出力する。VM / NTTP / AOT の回帰テストと README / SYNTAX を更新。

- `fix: 文字列と数値の比較で浮動小数変換を正しく丸める・アンダーフローを拒否する（#33）` — `compare_ops.hpp` の `parse_float_strict` を実行時は `from_chars`（Glaze の fast_float、未導入時は `std::from_chars`）で正しく最近接丸めし、NTTP の定数評価時は多倍長整数による厳密な十進→double 変換を実装。`1e308` の比較が精度不足で不一致になる問題と、`1e-400` が `0.0` にアンダーフローして一致扱いになる問題を修正。VM / NTTP / AOT の回帰テストと README / SYNTAX を更新。

- NTTP で `trim_blocks=true` のとき、VM と同様に `{{else}}` 直後の改行を 1 つだけ除去するように修正（#39）。

- `fix: replace / pluralize のフィルタ引数分割が引用符内のカンマを考慮するよう修正する（#34）` — `parse.hpp` に `find_filter_arg_comma` を追加し、ダブルクォートで囲まれた引数内のカンマを考慮してトップレベルのカンマだけで引数を分割するよう修正。`replace(",", ";")` や `pluralize("a,b", "c,d")` が壊れず動作する VM / NTTP 回帰テストを追加。

- `fix: -fno-exceptions ビルドの format 書式検証を型ごとの文法に合わせて厳密化する（#32）` — `serialize_value.hpp` の `is_valid_format_spec` で、整数への精度指定（`.2c` 等）・`n` 型・文字列の先頭ゼロ幅（`05`）や `L` 指定・先頭ゼロ幅（`005`）・char の不正フラグ・`c` 指定への sign/#/0・`char` 範囲外の整数 `c` を `std::format` の文法に合わせて拒否し、`vformat` による abort ではなく `invalid_format` を返すよう修正。`format_digits_overflow` は精度の先頭ゼロを許容するよう修正し、`test_no_exceptions` に char/double を含む不正・正常ケースの回帰テストを追加。

- `perf: 通常変数出力で loop 特殊参照チェックを早期スキップする` — `bytecode_exec.hpp` の `handle_emit_var` / `handle_emit_litvar` / `is_simple` 高速パスおよび `do_resolve_filtered` で、`special == none` の通常参照では `resolve_loop_special` / `resolve_loop_special_filtered` を呼ばないようにし、#27 の loop メタ対応による通常変数・フィルタ出力の性能回帰を解消。

- `fix: loop.* / loop.parent.* メタデータの生出力・フィルタ付き出力を VM / NTTP / AOT で解決する（#27）` — `bytecode_exec.hpp` の `emit_var` / `emit_litvar` / `is_simple` 高速パスおよび `do_resolve_filtered` で既知の `loop.*` / `loop.parent.*` メタデータをループ状態から出力・シリアライズするようにした。`{{{loop.index}}}` / `{{&loop.index}}` / `{{{loop.size}}}` / `{{loop.size | add(1)}}` / `{{{loop.key}}}` / `{{loop.key | upper}}` が空・`unknown_key` にならず描画される。`.size` 終端の生出力経路で `loop.size` が `emit_var_size` に落ちる不具合も修正。AOT (`injamm_codegen`) も既知の `loop.*` / `loop.parent.*` の raw・フィルタ付き出力とループ文脈収集に対応した。VM / NTTP / AOT の回帰テストと `SYNTAX.md` のループ変数説明を追加。

- `fix: 整数フィルタ add/sub/mul の 64bit オーバーフローを飽和演算で解消する（#28）` — `filters.hpp` と `codegen_helpers.hpp` の整数 `add` / `sub` / `mul` が `long long` の符号付きオーバーフロー（UB）を起こしていたため、`int_filter_math.hpp` の飽和演算ヘルパで `LLONG_MAX` / `LLONG_MIN` にクランプするよう修正。VM / NTTP / AOT の回帰テストを追加し、README / SYNTAX に飽和仕様を明記。

- `fix: round/pad/zerofill/precision フィルタに引数上限を設ける（#31）` — `round` の巨大精度による `pow10` 飽和（`-nan`）・長時間ループ、`pad` / `zerofill` の巨大確保を防ぐため、`pad` / `zerofill` 幅を 100,000、`round` / `precision` 精度を 30 にクランプするよう VM/NTTP (`filters.hpp`) と AOT (`codegen_helpers.hpp`) を統一。境界値の回帰テストを追加し、README / SYNTAX の実行限界を更新。

- VM と NTTP でフィルタチェーンの 5 個目以降を黙って無視せず、構文エラーを返すように修正（#50）。

## 2026-12-15

- `fix: NTTP の {{#if x | filter}} がフィルタを無視する問題を修正（#23）` — `bytecode_ct_compile.hpp` の `if_else` コンパイルでフィルタ付き条件に `resolve_filtered` → `filter_*` → `emit_if_filtered` を発行し、VM と同じ判定を行うようにした。`{{#if !x | filter}}` の否定フラグも分岐本体の入れ替えで反映。フィルタ結果が偽になるケース（`eq` / `is_neg` / フィルタチェーン）、否定、文字列フィルタ（`default`）の回帰テストを追加。

- `fix: VM の定数 if 最適化でスキップする分岐の閉じタグ検証を追加（#24）` — `bytecode_compile.hpp` の `skip_to_else_or_end` に期待する閉じタグキーとネストした開始タグのスタックを持たせ、`{{#if 0}}x{{/wrong}}` や `{{#if 1}}a{{else}}{{#foo}}x{{/bar}}{{/if}}` のような閉じタグ不一致を VM でも `syntax_error` にするようにした。`#break` / `#continue` / partial 参照をスキップ走査でブロック扱いしないよう整合性も修正。

- `fix: json フィルタが文字列・map・vector を正しく JSON エンコードするよう修正（#25）` — VM/NTTP の `json_serialize_value` が `ct_glz_reflectable` 型にしか `glz::write_json` を使っていなかったのを `glz::write_supported<V, glz::JSON>` で判定するよう変更し、`std::string` / `std::vector` / `std::map` / `std::optional` なども JSON 化されるようにした。`const char*` は nullptr を `null`、非 null を JSON 文字列として扱う。AOT の `codegen_load_filtered_json` も同じ `glz::write_supported` 経路へ統一し、文字列・vector・map の回帰テストを VM/NTTP に追加。`std::optional<const char*>{nullopt}` が `null` ではなく空文字になっていたため optional を再帰展開する処理を追加し、`const char*`（nullptr 含む）と `std::optional`（nullopt 含む）の VM/NTTP/AOT 一致テストも追加。

- `fix: 文字列リテラルに format/json フィルタを付けた場合の unknown_key を修正（#26）` — `bytecode_exec.hpp` の `do_resolve_filtered` で、コンパイル時に畳み込めないフィルタ付き文字列リテラル（キーが引用符付きリテラルのまま渡るケース）を文字列値として解決し、`json` / `format` の特殊処理も適用するようにした。不正 format は `invalid_format` を伝播する。AOT (`util/injamm_codegen.cpp`) の `resolve_filtered` もリテラルキーを直接ロードするよう対応。`bytecode_io.hpp` の var_ref 検証ではリテラルキーをフィルタ付き `resolve_filtered` 経路専用に限定し、他の命令からの参照・フラグ矛盾・フィルタなしを拒否する。VM/NTTP/AOT の回帰テストとバイトコード往復・改ざん検証テストを追加。

- `fix: int_filter eq が小数を long long に切り捨てる問題を修正（#29）` — VM/NTTP の `filters.hpp` と AOT の `codegen_helpers.hpp` で、小数・指数表記を含む値の `eq` を `double` 同士で比較するようにした。`1.9 | eq(1)` が偽になり、`1e30` での `long long` 変換 UB も解消。VM/NTTP/AOT の回帰テストを追加。

- `fix: string_filter substr の length=0 と start+length オーバーフローを修正（#30）` — `substr(n)` は末尾まで、`substr(n,0)` は空文字、負の length は末尾までとして扱い、`start + length` の int オーバーフローを排除した。VM/NTTP と AOT の `filter_substr` を同一規則に揃え、AOT 生成の `filter_substr` 第2引数を符号付き 32bit として出力するよう修正。`parse_int_arg` は先頭空白を読み飛ばし `substr(1, -1)` の負の length が正数扱いになる問題も解消。VM/NTTP/AOT の境界・負数・巨大 length 回帰テストを追加。

## 2026-12-12

- `fix: VM/NTTP の明示的 glz::meta 解決・const char* メンバ対応・reflect::size==0 ガード追加（#18）` — VM/NTTP が明示的 `glz::meta<T>` / `glz::merge` 特殊化型に対しても常に `glz::to_tie()`（pure reflection）を呼んでいた不具合を修正。(1) `glz_dispatch.hpp` に `has_explicit_glz_meta_v`・`glz_lazy_fields`・`glz_prepare_fields`・`glz_field_at<I>`・`glz_get_field<I>`・`glz_field_t<V, I>` を追加し、`bytecode_exec.hpp`（`visit_field_by_index` / `process_terminal_node` / `process_intermediate_node` / `for_each_field` / 構造体セクション反復）・`ct_exec.hpp`・`bytecode_compile.hpp`・`bytecode_ct_compile.hpp` の全経路で、明示的 `glz::meta` / `glz::merge` 型は `glz::reflect<U>::values` 経由（メンバオブジェクトポインタは直接 `v.*elem`、その他は `glz::get_member()`）で解決するよう統一。`V` のみに依存する `glz_prepare_fields` / `glz_field_at<I>` へ集約することで `bytecode_exec.hpp` 側の重複ラムダ展開（Clang ASan ピーク RSS 増大）を回避しつつ、明示的 `glz::meta` / `glz::merge` は `glz_lazy_fields<U>` でインデックス確定後にのみ該当メンバを遅延評価するため、未使用の callable metadata や `glz::merge` accessor を実行しない。(2) `bytecode_exec.hpp` の各リフレクション走査へ `sz == 0` ガードを追加し、空構造体や `glz::meta` なしの `const char*` 構造体など `glz::reflect<T>::size == 0` となる型でも `glz::get<0>` の `static_assert` でコンパイル失敗しないよう修正。(3) VM `size_of_field` に `char_pointer_v` 分岐（`to_sv(field).size()`）を追加して AOT `value_size` と一致させ、`json_serialize_value` を `ct_glz_reflectable<V> && glz::write_supported<V, glz::JSON>` へ修正、`serialize_for_filter` の `std::optional<const char*>` も `to_sv` 経由に統一。(4) `util/injamm_codegen.cpp` の `cg_truthy` で `const char*` が `nullptr` のときに UB を起こさないよう `injamm::detail::to_sv(v)` 経由に修正し、`emit_if` / `emit_if_and` / `emit_if_or` / `emit_if_not` の真偽評価も `static_cast<bool>` から `cg_truthy` 経由へ統一（空文字 `const char* ""` が AOT で真と誤判定される不整合を解消）。(5) `CaseStringPointerData` に `glz::meta` を定義して `test_codegen_live` の `string_ptr_section`・`size_cstring_text_ptr` を VM 比較へ戻し、`string_ptr_ops`・`glz_merge_fields`・`zero_reflect_*`（VM/NTTP/AOT 3 バックエンド一致）および `tests/test_injamm_meta.cpp`（GCC ASan リロケーション上限対策で Catch2 テストを `injamm_tests` / `injamm_ct_tests` / `injamm_meta_tests` へ分割）の回帰テスト（遅延評価テスト含む）を追加、`README.md` / `SYNTAX.md` に `const char*` メンバの `glz::meta` 要件を明記。

## 2026-12-11

- `perf: root フォールバック不要な partial の VM 高速パス（is_simple）を維持（#13）` — partial の参照スコープ正規化（`mark_partial_scope`）をキー単位の型付き判定（`bytecode::mark_partial_scope_self` / `bytecode_compile.hpp` の `root_may_have_key<T>`・`mark_partial_scopes_with`、関数ポインタ型消去で非テンプレート化）へ改善。静的構造が確定しているルート型（`ct_glz_reflectable<T> && !runtime_field_accessible<T> && !forward_iterable<T>`）に存在しない単一キー参照（ドットなし）はルートフォールバックが絶対に成功しないため `root_fb_none` のまま維持し、全参照で不要であれば `is_simple`（VM 高速パス）を保持する（明示 `root.X` と要素専用キーの組み合わせも `is_simple` を維持）。ドットパス・ルート型に存在するキー・`runtime_field_accessible` なルート型は従来どおり保守的に `root_fb_unproven` + `is_simple = false` へフォールバック。`set_partial_entries` および `engine<T>(detail::bytecode)` は COW 再帰正規化で共有 `shared_ptr<bytecode>` を破壊せず、異型 `make_partial` やデシリアライズ済み `.bc`・手組 bytecode に対してもロード先の型 `T` に合わせて安全に正規化する。あわせて `is_simple` 高速パスの `emit_litvar` / `emit_litvar_raw` に `[[unlikely]]` 付きのループ束縛フォールバック（`try_resolve_loop_binding`）を追加して通常パスと整合させ、`examples/codegen_bench` に要素専用 partial (`render_h`)・root 参照 partial (`render_i`) の 2 ワークロードと、インライン/外部/リロード/異型 COW/runtime_field_accessible/ネスト束縛の回帰テストを追加。

## 2026-12-10

- `fix: wasip1 CI の throw 検査が C++ キーワード一覧文字列を誤検出する問題を修正` — `bytecode_io.hpp` の `is_cpp_keyword` が文字列リテラル `"throw", "true", "try", …` を含むため、wasip1 ジョブの raw `throw` 検査（`-fno-exceptions` 担保）が実態のない `throw` を検出して失敗していた。当該キーワード一覧の行だけを検査から除外し、実際の `throw` 文は従来どおり検出する。

- `fix: Emscripten テストが起動直後に Aborted(OOM) で失敗する問題を修正` — テストバイナリのヒープ使用量が Emscripten 既定の `INITIAL_HEAP`（16MB）を超えたため、`injamm_tests`（Emscripten 向け）に `-sALLOW_MEMORY_GROWTH=1` のリンクオプションを追加。メモリ不足で grow できず abort していたのを解消する。

- `fix: windows-msvc の codegen ケース生成が join のパイプ区切りで失敗する問題を修正` — テンプレート `join("|")` の埋め込み引用符で Windows cmd の引用状態が切り替わり `|` がパイプ演算子として解釈され、`injamm_codegen` のカスタムビルドが「パスが見つかりません」で失敗していた（MSB8066）。AOT ライブケースの区切りをカンマに変更（パイプ区切り自体は VM/NTTP テストで検証を維持）。

- `fix: raw {{{this}}} の AOT/VM/NTTP 統一・optional enum フィルタ・unsigned 64bit enum 名比較の非 narrowing 化・CI 全ジョブ -j1 化` — 4 件を修正。(1) **raw `{{{this}}}` / `{{&this}}`**: `bc_opcode::emit_this` の `operand`（`0` = escaped、`1` = raw、v7 ローダで `<= 1` を検証）を利用し、`bytecode_compile.hpp`・`bytecode_ct_compile.hpp`・`bytecode_exec.hpp`・`util/injamm_codegen.cpp` で `{{{this}}}` / `{{{.}}}` / `{{&this}}` を 3 バックエンド共通で生出力するよう修正（旧実装は AOT で存在しない `cg_loop_get_74686973` を生成してコンパイル失敗、VM では空出力、NTTP では HTML エスケープされていた）。(2) **optional enum 等のフィルタ**: `codegen_helpers.hpp` の `codegen_load_filtered` / `codegen_load_filtered_formatted` で `std::optional` を先に展開するよう修正（Glaze 有効時に `std::optional<Enum>` へ `.data()/.size()` を呼んでコンパイル失敗していた問題を解消）。(3) **unsigned 64bit enum 名比較**: `enum_io.hpp` に narrowing しない `enum_name_to_underlying<E>` を追加し、`enum_name_to_int<E>` は `long long` 範囲外で `nullopt` を返すよう修正。`bytecode_compile.hpp`・`bytecode_ct_compile.hpp`・`bytecode_exec.hpp`・`codegen_helpers.hpp` で `int` 範囲外の列挙子名（`UINT64_MAX` 相当の `"max"` 等）を narrowing せず基底型のまま比較するよう統一。(4) **CI 並列度統一**: `.github/workflows/ci.yml` の全ジョブ（GCC / ARM64 / Clang / MSVC / Emscripten / WASI / macOS / Sanitizer / codegen）の `cmake --build` に `--parallel 1`、`ctest` に `-j1` を設定。回帰テスト: raw `{{{this}}}`・`optional<CaseLevel>` フィルタ・`UINT64_MAX` enum 名比較（VM / NTTP / AOT 3 バックエンド live および CLI badbc）を追加。

- `fix: AOT の enum 出力を VM/NTTP と同じ serialize_enum へ統一し、README の enum サンプル出力を修正` — `codegen_helpers.hpp` の `append_value`（生出力）と `html_escape_append_value`（エスケープ出力）が enum の underlying 整数（例: `"1"`）を直接出力していたため、VM / NTTP と同一の `injamm::detail::serialize_enum(out, v, raw)` 経由へ統一（`CaseLevel::ready` が 3 バックエンドとも `"ready"`、未知値・`ENABLE_ENUM=OFF` 時は underlying 10進数出力）。あわせて `README.md` の enum サンプル出力（`inactive`）・表を実出力へ合わせ、VM / NTTP / AOT の 3 バックエンド enum 出力回帰テスト（escaped / raw / filter / 未知値）を追加。

- `fix: load_bytecode(std::istream&) の OOM/ストリーム異常エラー化と生成 AOT ヘッダの Glaze 非依存フォールバック維持` — 2 件を修正。(1) **`load_bytecode(std::istream&)` の例外・サイズ安全化**: `detail::read_stream_to_buffer` を追加し、入力ストリームの初期/途中エラー（`badbit` / 非 EOF `failbit` / `std::ios_base::failure`）を `error_code::no_read_input` へ、64 MiB 上限超過および `std::bad_alloc` / `std::length_error` を `error_code::out_of_memory` へ変換するよう修正（span 版 `load_bytecode` も割り当て/length 例外を `out_of_memory` 化）。(2) **生成 AOT ヘッダの Glaze 非依存フォールバック**: 生成ヘッダと `codegen_helpers.hpp` で `__has_include(<glaze/glaze.hpp>)`（および `INJAMM_CODEGEN_NO_GLAZE`）により `INJAMM_CODEGEN_HAS_GLAZE` を自動判定し、Glaze 不在時は通常構造体の直接メンバアクセスおよび標準ライブラリのみのフィルタロード（`codegen_load_filtered*`）へフォールバックするよう修正。Glaze 存在時は `glz::meta` メンバ名オーバーライド・構造体 JSON 出力を自動で有効化。あわせて Glaze / enchantum のインクルードパスを持たない独立テスト `test_codegen_noglaze`（`codegen_noglaze_test`）を CMake / CI へ追加し、`README.md` に Glaze-optional 契約とストリーム上限を明記。

- `fix: AOT 比較 RHS ループ文脈取得・enum 浮動小数/符号混在比較・Glaze メンバ名オーバーライド対応・CLI namespace/prefix 検証・README 更新・MSVC AOT CI 追加` — 6 件を修正。(1) **比較 RHS のループ文脈取得**: `injamm_codegen` の `comparison_needs_loop_context` が `comparison_guard_full`（LHS/RHS 双方の active ガード）を参照するよう修正し、`loop_special_requires_active` に `loop.is_first/is_last/is_even/is_odd` も追加。`{{#if level == this}}` 等の RHS のみがループ文脈に依存する比較でも外側ループがインデックス化され、VM/NTTP/AOT で結果が一致。(2) **enum × 浮動小数・符号混在整数**: `codegen_helpers.hpp` の `codegen_compare` で `this_` / `loop_special` / `parent_loop_special` も `compareEnumVariable` 経由に統一（`level == this` の `double` 1.1 が `long long` へ切り捨てられる問題を解消）。`compareEnumVariable` / `compareArithmeticVariable` / `compareStringVariable` および VM `bytecode_exec.hpp` の `visit_rhs` で signed/unsigned enum × signed/unsigned 64bit 整数（`enum(-1)` vs `UINT64_MAX` 等）を厳密比較するよう統一。(3) **Glaze メンバ名オーバーライドの AOT 対応**: `codegen_helpers.hpp` に `codegen_field_detail`（`consteval` インデックス解決 + `glz::get_member` / `glz::to_tie`）を追加し、`injamm_codegen` のフィールドアクセスを `cg_seg_*` / `cg_path_*` 経由へ統一。`glz::object("alias", &T::internal)` を持つ型でも AOT がコンパイル・解決可能（通常構造体は `requires` 経由で直接アクセスを維持）。(4) **CLI `-n` / `-p` の識別子検証**: `is_valid_cpp_namespace`（`::` 区切りの非予約語 C++ 識別子）および `is_valid_cpp_ident` で `-n`/`-p` を CLI 入口と `code_generator::generate()` の双方で検証し、生成コードへの任意トークン注入を防止。(5) **README 更新**: `README.md` の enum 比較制約および出力サンプルを現行仕様・実出力へ更新。(6) **MSVC CI での AOT 回帰有効化**: `.github/workflows/ci.yml` の `windows-msvc` ジョブに `-DBUILD_UTIL=ON` を追加し、`CMakeLists.txt` の MSVC ターゲットへ `/utf-8`・`/bigobj` を設定、`test_codegen_badbc.cpp` のコマンド呼び出しを Windows `cmd.exe` 対応に改善。回帰テスト: 比較 RHS `this`/`loop.index`・`enum == 1.1`・`enum(-1) vs UINT64_MAX`・`glz::meta` エイリアス（VM/NTTP/AOT 3 バックエンド live）および `-n`/`-p` 注入拒否（CLI badbc）を追加。

## 2026-12-09

- `fix: 比較 RHS 束縛優先順位・未知 loop.* 比較と .size・明示 root.loop 実フィールド解決・filter_flags 完全一致検証・enum vs float 比較・CI での AOT 回帰有効化` — 6 件を修正。(1) **比較 RHS の束縛優先順位**: `injamm_codegen` に `cg_bind_rhs_*` と `resolve_compare_rhs_access` を追加し、`compare_operand_kind::variable` の比較 RHS を VM/NTTP と同じ `現在値 → ルート → 外側ループ束縛` 順に統一（`{{#items}}{{#if this == items}}...` がルート `items` を参照し 3 バックエンドで `NNN` に一致）。(2) **未知 `loop.*` 比較と `.size`**: `injamm_codegen` に `cg_loop_val_*` / `cg_loop_opt_size_*` を追加し、`collect_two_stage_keys` の比較 LHS/RHS にも `collect_loop_unknown` を適用。未解決 `loop.foo == "REAL"` 等を実フィールド走査へフォールバックするよう修正。あわせて `emit_loop_unknown_size` / `emit_var_size` で実在フィールド不在時に `error_code::unknown_key` を返すよう VM と一致させた（`loop.index.size` / `loop.parent.index.size` が 3 バックエンドで `unknown_key`）。(3) **明示 `root.` の loop メタ再分類抑止**: `bytecode_compile.hpp`・`bytecode_ct_compile.hpp`・`bytecode_exec.hpp`・`bytecode_io.hpp`（`re_resolve_var_ref` / `is_valid_var_ref_metadata`）・`util/injamm_codegen.cpp` で `is_explicit_root` 参照を `special = none` / `is_loop_parent = false` として扱い、`root.loop.index` / `root.loop.parent.index` が特殊ループ値ではなくルート構造体の実フィールドとして解決されるよう修正。(4) **`filter_flags` 完全一致検証**: v7 ローダ `is_valid_var_ref_metadata` で `ref.filter_flags != expected_flags` を検証し、`to_json` / `format` フィルタ存在時の必須ビット欠落を拒否。(5) **enum vs float 比較**: `codegen_helpers.hpp` の `codegen_compare`（`float_literal`）および `compareEnumVariable`（浮動小数変数）で enum の underlying 値を `double` 比較するよう修正（`level == 1.0` が 3 バックエンドで真）。(6) **CI での AOT テスト実行**: `.github/workflows/ci.yml` に `BUILD_UTIL=ON` の `codegen` ジョブ（GCC / Clang、`--parallel 1`）を追加し、`test_codegen_live` / `test_codegen_badbc` 等の AOT 回帰を通常 CI に組み込み。回帰テスト: 比較 RHS 優先順位・未知 `loop.*` 比較と `loop.index.size` エラー・明示 `root.loop.*`・enum vs float（VM / NTTP / AOT 3 バックエンド live）、`filter_flags` 欠落・`root.loop.parent.index` メタデータ矛盾（stream / span / CLI badbc）を追加。

- `fix: AOT 参照優先順位統一・VM/NTTP の filter/section/inverted ループ束縛・v7 ローダ整合性検証・AOT 識別子注入対策` — 4 件を修正。(1) **AOT 参照優先順位**: `bc::var_ref` と `to_bc_bytecode` に `binding_first` を引き継ぎ、`cg_bind_*` ヘルパへ現在スコープ値 `cur` と束縛要素 `v` の両方を渡すよう修正。`binding_first` 未確定時は現在要素のローカルパス（`cur.items.name`）をループ束縛（`v.name`）より優先し、`binding_first` 確定時は `cg_bind_bf_*` で束縛優先とする VM/NTTP canonical 順へ統一。`emit_inverted` も `resolve_value_access` 経由に統一。(2) **VM/NTTP の filter・section・inverse section ループ束縛**: `bc_loop_state` に `binding_filter_resolve`・`binding_section` を追加し、`binding_truthy` / `binding_size` を存在判定可能な `std::optional` 化。`do_resolve_filtered`・`do_section`・`do_inverted` で `{{items.name | upper}}`・`{{#items.children}}`・`{{^items.children}}`（および外側ループ束縛・`callback_sink`）を解決可能にし、3 バックエンド（VM/NTTP/AOT）を整合させた。(3) **v7 ローダのメタデータ整合性検証**: `is_valid_var_ref_metadata` / `is_valid_compare_ref` で `has_dot`・`is_loop_parent`・`is_explicit_root`・`binding_first`・`filter_flags`・比較 RHS の `compare_rhs_has_dot`/`compare_rhs_root`/種別別テキスト・bool バイト値域（0/1）・非比較命令からの比較 `var_ref` 参照を検証し、`read_u8` が既存エラーコードを `no_read_input` で上書きする不具合も修正。あわせて `compile_if` で比較演算子時に不要な式全体 `var_ref` を生成しないよう修正。(4) **AOT 識別子注入対策**: v7 ローダで `var_ref.key`・比較変数 RHS のパス構文および 64bit 整数リテラル文字列を検証し、さらに AOT `find_unsupported` で純粋な C++ 識別子ドットパス（非キーワード・配列添字不可）以外を拒否。`call_partial` の partial 名も `cpp_string` でエスケープ。回帰テスト: ローカルパス vs 束縛競合・filter/section/inverted ループ束縛（VM/NTTP/AOT 3 バックエンド live）・メタデータ改変および識別子注入拒否（stream/span/CLI badbc）を追加。

## 2026-12-08

- `fix: CI 失敗の修正（MSVC constexpr・no-enum テスト・テスト TU 分割）` — (1) `parse_float_strict` の `std::isfinite` をビット判定（`is_finite_double`）へ置換。MSVC の `std::isfinite` は非 constexpr で、指数表記リテラルを含む NTTP テンプレートが `C2131` でコンパイル不能だった（`{{#if ratio == 1.5e1}}`）。(2) 要素 enum と列挙子名リテラルの比較テスト（VM/NTTP）を `#ifndef INJAMM_NO_ENUM_REGISTRY` でガード。`ENABLE_ENUM=OFF` では列挙子名を解決できないため従来の enum テストと同方針に統一。(3) テスト TU のコンパイラメモリ肥大（GCC -O0 で 15GB 超）による CI OOM 対策として、`test_injamm.cpp` / `test_injamm_ct.cpp` の後半を複数 TU へ分割し共有 fixture をヘッダへ抽出。CI の GCC ビルドは `--parallel 2` に制限し、wasip1/wasip2 の wasmtime 取得を固定バージョンの直接 URL（`curl -f`）へ変更（GitHub API のレート制限で空バージョンになり 404 を取得していた）。(4) NTTP コンパイル時評価で `string_view::find(char)` / `find(文字列)` を使っていた箇所（`ct_root_path_exists` のドット探索・比較 RHS のエスケープ判定・論理 if の `||` / `&&` 分割）を既存の手書き `constexpr_find` へ置換。GCC 16 + UBSan では libstdc++ の `find` が定数評価できず、`{{#if loop.foo}}` 等の NTTP テンプレートが sanitizer ビルドでコンパイル不能だった。

## 2026-12-07

- `fix: 到達可能な null partial の読み込み拒否と動的 uint64 数値文字列比較を厳密化` — v7 ローダは `call_partial` が指す partial entry の実体を検証し、未コンパイル null placeholder は到達可能な呼び出しから参照されない場合だけ round-trip 可能にした。VM / NTTP / AOT の動的な数値文字列は `int64 → uint64 → finite float` の順で分類し、`UINT64_MAX == "18446744073709551614"` を double に丸めず非等価と判定する。stream/span/CLI、VM/AOT live、README/SYNTAX の回帰を追加。

- `fix: 指摘対応 5 ラウンド目 — 制御グラフ closer/空 partial・空 str1 フィルタ・論理 if の root 正規化・64bit 整数リテラル比較` — レビュー指摘 5 件を修正。(1) **制御グラフ**: else を持たない section に非ゼロの `operand3`（else ジャンプ先）が残る bytecode を拒否。`emit_end` の operand を 0 または opener インデックス、`emit_endif` の operand を 0 に制限し、closer と opener/else の対応を厳格化。partial エントリに `has_bc` フラグを追加し、未コンパイルの自己参照プレースホルダ（null）だけを許容、実体のある空 partial（halt すら無い）は拒否。(2) **空文字列フィルタ引数**: `pluralize("", "items")` / `replace("", "x")` で空 str1 のとき VM が str2 を失い、NTTP/AOT と出力が分岐していた。VM コンパイラも str1+str2 の 2 literal を常に確保・照合するよう修正。(3) **論理 if の root 正規化**: VM の `&&`/`||`/`!` が `add_var_ref` を直接使い `root.` / `.size` / 束縛正規化を迂回していたため、通常参照と同じ `add_resolved_var_ref` に統一。NTTP も `&&` / `||` を `emit_if_and` / `emit_if_or` へ脱糖し、両オペランドを root / `.size` 正規化。`root.flag && root.n` / `root.items.size && root.n` / `!root.flag` を VM/NTTP/AOT で一致。(4) **64bit 整数リテラル**: `int` 範囲外の比較 RHS を `int64_literal` / `uint64_literal` として型付き保持（`compare_rhs_text` に十進表現）。VM/NTTP/AOT は `long long`/`unsigned long long` で厳密比較し、`UINT64_MAX` 近傍や `LLONG_MIN` を `double` に丸めない。ローダも literal の parse を検証。(5) README/SYNTAX/CHANGELOG を実装保証に同期。回帰テスト: else 無し section の残存 else ターゲット拒否、空 partial 拒否・null プレースホルダ round-trip、`pluralize("", "items")`、論理 root/`!root`/`.size` 論理条件、`UINT64_MAX-1 == UINT64_MAX` の非等価、文字列 vs `UINT64_MAX` literal、`LLONG_MIN` literal（VM/NTTP/AOT 明示期待値）。

## 2026-12-05

- `fix: 制御グラフ OOB・filter metadata と命令列の照合・明示 root の比較/partial 対応・指数/optional/unsigned 比較` — レビュー指摘 5 件を修正。(1) **Critical**: v7 グラフ検証が `emit_section.operand3` などのジャンプ先に `instruction_count` を許し、到達可能性配列の外へ書き込んでいた（ASan heap-buffer-overflow）。全ジャンプ先を `target < instruction_count` に制限し、到達配列の書き込みも範囲内に限定。非空 graph と最終命令ただ 1 つの halt を必須化（空 bytecode は拒否）。(2) **filter metadata と命令列の不一致**: loader が `resolve_filtered` の件数・後続 `filter_string/int/float` の種別・引数・文字列リテラル値と `var_ref.filters` / `int_filters` / `float_filters` / `filter_order` を照合し、終端命令（`emit_filtered` / `emit_filtered_raw` / `emit_if_filtered`）と孤立 filter 命令も検証。VM が命令の literals を、AOT が var_ref を読むことによる出力分岐を防止。`replace` / `pluralize` の空 str2 も常に literal として確保するよう VM コンパイラを修正。(3) **明示 root.X の不完全対応**: `bc_var_ref::is_explicit_root` と `compare_rhs_root` を追加・シリアライズし、partial の `mark_partial_scope` が明示 root を未実証へ落とさないようにした。VM の比較 RHS・LHS、emit/raw、if 真偽、`.size` は明示 root で値側・束縛を走査しない。AOT も `is_value_relative` / `resolve_access` / `resolve_value_access` / 2 段解決ヘルパ収集・比較 RHS の `.size` で明示 root を尊重。NTTP `to_bytecode` も両フラグを伝播。(4) **比較の未対応ケース**: `parse_float_strict` に指数表記を追加、`std::optional<unsigned long long>` の RHS を u64 のまま保持、浮動小数/数値文字列 LHS と `UINT64_MAX` の比較を `long long` 経由にしない（VM / AOT 共通）。`parse_u64_strict` を追加し、文字列 LHS が `long long` に収まらない正値でも桁落ちしない。(5) 文書を実装に合わせて更新（制御グラフ・filter metadata・明示 root・比較の保証範囲）。回帰テスト: `target == instruction_count` 拒否、filter 種別/リテラル不一致拒否、partial 内 `root.X`（emit・比較 RHS・NTTP）、`1.5e1`、`optional<UINT64_MAX>`、`double`/文字列 vs `UINT64_MAX`（VM/NTTP/AOT 明示期待値）。

## 2026-12-05

- `fix: 定数畳み込みの混在フィルタ順・root 参照の全経路解決・符号混在と巨大数値文字列の比較・制御グラフ/filter metadata の追加検証` — レビュー指摘 4 件を修正。(1) **定数畳み込みの混在フィルタ順**: 文字列リテラル定数畳み込み（`try_fold_string_constant`）がフィルタ種別ごとのグループ順で適用され、`{{ "3" | add(1) | repeat(2) }}` が `"12"` になっていた（実行時は `"44"`）。`filter_order`（記述順タグ列）を受け取りテンプレート順に適用するよう VM コンパイラと NTTP コンパイル時畳み込みの両方を修正。(2) **`root.X` の全経路解決**: `root.` 接頭辞を出力・raw だけでなくフィルタ・`{{#if}}`・比較の左右辺・セクション・逆セクションでも剥がしてルート強制（`root_fb_proven`）で解決するよう VM コンパイラ / NTTP / AOT を統一。`root.items.size`（フィルタ付き含む）も `.size` 専用オペランドの base キーへ正規化。旧実装は `root.items` を値側から先に解決したり、`root.x | filter` がルートを参照しなかった。(3) **比較の符号混在と巨大数値**: `long long` LHS と `unsigned long long` RHS の比較で unsigned を `long long` にキャストして桁落ちしていたため、`compare_ll_vs_unsigned`（負の符号付きは任意の非負 unsigned より小さい）を追加し VM / AOT で共用。unsigned 64bit 同士（両方 `LLONG_MAX` 超）も unsigned のまま比較するよう修正（AOT が `long long` 経由で誤判定していた）。巨大な数値文字列が `double` の `inf` に飽和して `> 0` が真になっていたため `parse_float_strict` で非有限値を拒否（数値として扱わない）。(4) **制御グラフ / filter metadata 検証**: `emit_if` 系の false ジャンプ先が対応する `emit_endif`/`emit_else` 構造と一致することを検証（旧実装は前方性のみ）、partial 本体にも同じグラフ検証を再帰適用、`filter_order` のタグ別件数が実際の string/int/float フィルタ件数と一致することを検証、`filter_string` の文字列引数リテラルインデックス範囲を検証。回帰テスト: 定数畳み込み混在順（VM/NTTP/AOT）、root の全経路（VM/AOT）、符号付き 0 vs `UINT64_MAX`、巨大数値文字列、emit_if 不正ジャンプ先・不正 partial・不正 filter_order・範囲外フィルタ引数の拒否（CLI badbc）

## 2026-12-04

- `feat: bytecode v7-only 化・3 reader 共通の命令グラフ検証・型付き比較オペランド・.size 専用オペランド・参照解決の canonical 順統一・AOT helper を include/ へ統一` — **破壊的変更**を含む。(1) **[破壊的変更]** バイトコード形式を **v7-only** にした。writer（stream/span `save_bytecode`）は常に 7 を出力し、3 reader（stream loader / span loader / `injamm_codegen` CLI）は `version != 7` を即座に `type_mismatch` で拒否する。v1–v6 の `.bc` に対する互換読み込み・自動変換は提供しない（テンプレートから再生成すること）。stream loader は全ストリームを読んで span 版へ委譲する単一実装に統合し、旧 CLI 独立リーダ（`reader` クラス + `validate_bytecode`）は削除して `load_bytecode<DummyCtx>` + 変換アダプタに置き換えた。v7 の検証は `bytecode_io.hpp` の `validate_bytecode_graph` に集約: opcode 範囲・literal/var/jump 境界・**後方/自己ジャンプ（無限ループ）の拒否**・**block 対応（emit_else/emit_endif/emit_end のネスト・二重 else・未閉鎖）**・**`emit_else.operand == 0`（pc=0 への無限ループ）の拒否**・比較 var_ref の payload 整合（`none`+payload の拒否を含む）・`root_fallback` 値域・`emit_at_section.operand2` は 0..4（旧ライブラリの `> 2` は codegen 生成の index1/size 種別を誤拒否する潜在バグだった）・`literal_total_size` 一致・**末尾未消費バイトの拒否**（トップレベルのみ）・`is_simple` 整合。回帰テスト: v7 round-trip（stream/span）、v1/v6/v8 拒否、emit_if 自己ジャンプ拒否、endif/else 単独拒否、root_fallback=3 拒否、トレーリングバイト拒否（stream/span）。(2) 比較 RHS を**型付きオペランド**へ統一（`compare_operand_kind` に `float_literal` / `field` / `this_` / `loop_special` / `parent_loop_special` を追加、`bc_var_ref::compare_rhs_float` を追加・シリアライズ）。VM compile は RHS を構文から分類し、実行時は種別ごとに解決する。**inactive な loop メタ RHS は 0 と比較せず未解決**（`{{#if x == loop.index}}` ループ外は常に偽）。`{{#if price == 19.99}}` の浮動小数リテラル比較を新規サポート（旧実装は variable として解決失敗し常に偽だった）。`{{#if s == ""}}` の空文字リテラル比較と「RHS なし」を区別（NTTP は `compare_rhs_has_value` フラグで分離、旧実装は空文字 RHS が真偽判定に落ちていた）。文字列 → 数値の変換は整数・浮動小数を分離（`compare_ops.hpp` の `parse_int_strict` / `parse_float_strict` / `compare_values` を VM と AOT `codegen_helpers.hpp` で共用）。enum LHS × 文字列リテラル RHS は実行時 `enum_name_to_int` で解決（AOT も同一規則に修正、旧実装は 0 と誤比較）。文字列 LHS × 浮動小数 RHS も数値比較に対応。比較 LHS も `mark_binding_first` を評価し、`handle_emit_if_cmp` の LHS チェーンに束縛ステップを追加（束縛名と同名キーの比較が root 側を見ていた問題を修正）。(3) `.size` を**専用オペランド**（`bc_var_ref::is_size_ref` + base キー）へ正規化し、emit / raw / filter / if / 比較（LHS・RHS）/ セクション / 逆セクション / partial の全経路で共用。サイズ取得は 1 関数（`size_of_field`: `.size()` → iterator distance → optional 1/0）に集約し、`handle_emit_var_size` / `do_resolve_filtered` / `eval_var_truthy` / `handle_emit_if_cmp` / `do_section` / `do_inverted` から利用。VM compile は `add_resolved_var_ref`（全経路共通入口）で `.size` 終端キー（既知 loop メタ以外）を正規化。`{{#if items.size}}` / `{{#if items.size == 2}}` / `{{#items.size}}` / `{{^items.size}}` / `{{x == items.size}}` を VM/NTTP/AOT でサポート（旧実装は emit のみ対応で if/セクションは誤出力または未解決だった）。AOT は `resolve_if_access` / `resolve_compare_lhs` / `emit_section_dispatch` / `emit_inverted` に `value_size` ベースの同一規則を実装。同一セクション名の `.size`（`{{#fl}}[{{fl.size}}]`）は root 側コンテナサイズを指す既存意味論を維持（size 参照には `mark_binding_first` を適用しない）。NTTP は `is_size_refs` チャンクフラグ → `to_bytecode` で伝播（旧実装は伝播漏れで NTTP の `.size` 比較/セクションが container 反復や未解決になっていた）。(4) 参照解決の **canonical 順**（既知 loop メタ → 現在値フィールド → 外側ループ束縛 → 親 loop メタ → root → absent）を `bytecode.hpp` に文書化し、VM compile/exec / NTTP / AOT で一致させた。`emit_var` が `field_index == UINT32_MAX` のときだけ `mark_binding_first` を呼んでいたため、root 解決が先に成功した自己参照セクション（`{{#values}}{{values}}{{/values}}`）で VM だけ root を描画する不一致を修正（束縛優先に統一、NTTP と一致）。partial スコープ（`mark_partial_scope`）が未知 `loop.*` メンバーを root フォールバック対象に含めず、partial 内 `{{loop.foo}}` が空出力になる問題を VM/NTTP 共通で修正。束縛サイズ参照用の `bc_loop_state::binding_size`（`resolve_binding_size<ElemT>`）を追加し、先祖リライトされた `.size` 束縛パス（`{{#outer}}{{inner.size}}`）を型消去のままサイズ解決。(5) join 区切りの固定長エスケープ: テンプレートの文字列リテラル（join 区切り・比較文字列）で `\n` `\t` `\r` `\0` エスケープをサポート（`parse.hpp` の `unescape_string_literal`）。VM compile は join 区切りを literals へ materialize（一時文字列への string_view を残さない）、NTTP `to_bytecode` も同様。codegen は NUL・制御文字を 3 桁 8 進エスケープで C++ に埋め込む（生バイト埋め込みによる `-Werror` 失敗・出力切断を回避）。全 append は明示バイト長（`hot_append`）で NUL を含む区切りも切断されない。回帰テスト: join の NUL/タブ/改行区切り（VM）。(6) AOT 共通ヘルパを統一: `test_codegen/codegen_helpers.hpp` を `include/injamm/codegen_helpers.hpp` へ移動し、生成ヘッダは `<injamm/codegen_helpers.hpp>` を include（`examples/codegen_bench` の古いコピーを削除、helper 分岐による未定義シンボルを解消）。(7) コード生成: `codegen_compare` / `compareString` / `compareStringVariable` / `compareArithmeticVariable` を型付き RHS 種別に対応（`loop_special` 等のメタ RHS はループ文脈式として渡し inactive は active ガードで偽）。`float_literal` RHS は `double_from_bits`（ビット列）で丸めなしに埋め込み。(8) ライブテスト（VM/NTTP/AOT 明示期待値）: float リテラル比較・`.size` の if/比較/セクション・join NUL 区切り・優先順位衝突（自己参照束縛・`loop.parent.index` とユーザーフィールド `index` の衝突）を追加。(9) CLI の partial テーブルを `std::unique_ptr` で保持（旧 raw `new` の意図的リークが LeakSanitizer で検出されるため）。(10) **指摘対応 2 ラウンド目**: ① 混在フィルタチェーン（`add(1) | repeat(2)` 等）が種別グループ順で適用され記述順を失う問題を `bc_var_ref::filter_order`（記述順タグ列・シリアライズ付き）で修正（VM/NTTP/AOT 同一順。実行時は filter_* 命令を 1 件ずつ命令順に適用し、文字列引数は literals に登録して operand3 経由で渡す）。② `binding_first` が round-trip で消失する問題をシリアライズで修正（コンパイル時の束縛実証は文脈型なしに再計算できない）。③ バリデータに**到達可能性解析と単一 halt（最終命令 1 件）**を追加（到達不能命令は VM と AOT で出力が分岐する）。④ 比較の unsigned 64bit 桁落ち（`compare_unsigned_vs_ll`）・optional LHS の有効値展開・NTTP 文字列リテラル RHS の固定長エスケープ展開を修正（VM/AOT 同一規則）。⑤ `root.X.size`（root 強制の .size 専用オペランド）を VM/NTTP/AOT でサポート。⑥ AOT の NUL を含む join 区切り・リテラル出力を明示バイト長 append に修正（`if (_jr)` ガード維持）。⑦ 負のフィルタ引数の AOT 生成を int32 表記に修正（`4294967295` → `-1`、-Werror 対策）。⑧ AOT の自己参照束縛（`{{#items}}{{items}}` は現在要素）・祖先束縛（外側ループ要素 `_itemN` を使用）・`.size` 参照の束縛一致除外を VM と同一規則に修正。回帰テスト: mixed filter order・negative filter arg・binding self/ancestor（live）・root size・optional LHS・unsigned LHS・CT escape 比較・深い block ネスト拒否を追加

## 2026-12-03

- `fix: 束縛キー比較の二重除去 OOB・NTTP 複数 join の UAF・join の continue/引用符区切り・未知 loop.* の root フォールバック三経路統一・比較の数値文字列/enum 名解決・dotted/filter .size・bytecode 検証強化・Clang strict AOT ビルド` — 8 件を修正。(1) **Critical**: `{{#items}}{{#if n == items.n}}` で変数 RHS をループ束縛に解決する際、呼び出し側が束縛名を除去した sub キーを `resolve_binding_var`（完全キーを受け取り内部で除去する契約）に渡していたため unsigned アンダーフロー → 範囲外参照（SIGSEGV）していた。完全キーをそのまま渡すよう統一。AOT も束縛キー参照（`items.n` 等）を生成コードの `cg_bind_*` ヘルパ（コンテナセクションのみ束縛・root_fb_proven はルート優先・スカラー/文字列/optional セクションは従来の full-key 二段解決）で解決し、旧実装が生成していた不正な `r.items.n` を解消。(2) **Critical**: NTTP `to_bytecode` が `literal_count` ちょうどで `literals` を reserve した後 join 区切りを追加していたため再確保で既存 `section_ops.str_arg1`（literals 要素を指す string_view）が dangling し、move 後の `rebind_views` の比較で UAF していた。join 区切り数の上限を事前計数して reserve。(3) join の挙動を統一: 本体出力の**後に** `{{#continue}}` した要素は出力も区切りも破棄（旧実装は出力が残り、区切りが消滅/持ち越し）、map 分岐は訪問ごとに `continue_flag` をリセット（持ち越しで以降の全区切りが消える）、`split_by_pipe` は引用符内の `|` をフィルタ区切りとして扱わない（`join("|")` が構文エラーになっていた）。VM 4 分岐（vector_like / map / set / forward_iterable）と AOT の `_jbuf` フラッシュで同一規則。(4) 未知の `loop.*` / `loop.parent.*` メンバー（`loop.foo` 等）を「実在フィールドとして 値 → 束縛 → root」の順で解決するよう三経路で統一。VM `resolve_ref_indices` と NTTP `resolve_field_indices` は既知メタ以外の special キーで早期 return せず root 型のパス解決（`root_fb` 設定、NTTP は新規 `ct_root_path_exists` で実在判定）を行い、AOT は `cg_loop_truthy_*` / `cg_loop_get_*` の第 2 引数に `root_expr()` を渡す（旧実装は value を二重渡しし root を探索していなかった）。`loop.parent.*` 既知メタの無効時フォールバックは従来どおり値側のみ（VM と同一）。(5) 比較の解決を拡張: 数値 LHS と数値文字列変数 RHS は数値比較（`{{#if target == numstr}}`）、数値 LHS と非数値文字列の `!=` は真、enum LHS と列挙子名の文字列リテラル/文字列変数は `enum_name_to_int` で実行時解決（NTTP 経路の要素型 enum が 0 と誤比較されていた）。AOT `codegen_helpers.hpp` の `compareArithmeticVariable` / `compareEnumVariable` も同一規則。(6) `.size` 参照を拡張: ドット付き base（`{{info.tags.size}}`）はセクション内で root フォールバック、フィルタ付き（`{{items.size | add(10)}}`）は `do_resolve_filtered` が base のサイズを `_filtered` に載せてフィルタチェーンへ渡す（AOT も `value_size` で同一生成）。`handle_emit_var_size` は「走査成功だが未発見」（スカラー要素のドットパス等）でも root へフォールバック。NTTP は `.size` 終端キーの root フォールバック設定を dotted base にも拡大。(7) bytecode 検証強化: loader（stream/span）と codegen CLI reader で、リテラルインデックスが範囲外（UINT64_MAX「文字列なし」センチネル以外）の filter 文字列引数・join 区切りを `syntax_error` で拒否（旧実装は黙って空文字列にしていた）。CLI reader は比較種別・`filter_flags`・セクションフィルタ種別・int/float フィルタ種別も検証。(8) 生成コードの未使用変数（`_root_control` / `_loop_controlN`）に `[[maybe_unused]]` を付与し、Clang `-Wall -Wextra -Werror` の strict AOT ビルド（`test_codegen_live`）が通るように。回帰テスト: 束縛キー比較・join 引用符区切り/出力後 continue/map continue・数値文字列変数比較・要素 enum 名比較・dotted/filter .size・未知 loop.* root フォールバック（VM / NTTP / AOT live）・範囲外リテラルインデックス拒否（loader stream/span + CLI badbc）を追加

- `fix: NTTP update_if の引数不一致・フィルタ合成順・join("")・比較式の special/parent/変数 RHS・未知 loop.* の実在フィールド解決・NTTP .size の root フォールバック・live テストの明示期待値化` — 7 件を修正。(1) **Critical**: `ct_parse.hpp` の `update_if` が 5 引数（then/else の開始・終了）に対し、loop.* セクションの else 無し分岐が 3 引数で呼んでいたため NTTP (`render<"...">`) が全テンプレートでコンパイル不能だった。else 引数にデフォルト値 `0` を追加（`update_section` と同一規則）。(2) セクションフィルタが左から右に畳み込まれていなかった: VM `kept()` が stride の相対位置を「take/skip 縮小後のウィンドウ lo 基準」で計算したため `{1,2,3,4,5,6}` の `stride(1,1) | skip(1)` が `246`（期待 `35`）になった。kept 判定を「ops を左から右に適用したとき各 abs_idx が脱落するか」の前向き畳み込みに書き換え（各 op は現在シーケンス内の位置と長さを変換）、AOT は生成コードに `constexpr cg_section_op` 配列 + `cg_kept` / `cg_kept_count` ヘルパ（codegen_helpers.hpp、VM と同一規則）を出力する方式に変更。(3) `join("")` の空区切りが `join_sep.empty()` で join 無しと区別できず VM では区切りが出力されず、AOT では本体出力自体が欠落していた。`section_window` に `has_join` フラグを追加し VM/AOT/NTTP で空区切りを有効な join として扱う。(4) 比較式 (`{{#if ...}}`) で `loop.parent.index == 0`・`loop.index == loop.index`・非ルート `score == target` が解決されなかった。VM `handle_emit_if_cmp` は LHS の `lp_index` 等の親ループメタ数値化と真偽系（`is_first` 等）の 0/1 化、RHS 変数の `loop.*` / `loop.parent.*` / `this` メタ数値化（this は現在要素を visit）を追加、AOT は `resolve_compare_lhs` / `get_compare_rhs_expression` を同一規則に（`comparison_uses_loop_context` を `comparison_guard` に置き換え、`loop.parent.*` は親ループ active ガード）、NTTP は LHS がルート型に実在しなくても比較チャンクに落とし、変数 RHS を `compare_rhs_is_vars`（ct_chunk/ct_var_ref に追加）で `to_bytecode` から `compare_operand_kind::variable` として伝播。(5) `{{#if loop.foo}}` 等**未知の loop.* メンバー**が VM `eval_var_truthy`（loop_unknown / lp_unknown の即 false）と AOT `resolve_if_access`（`"false"` 生成）で実在フィールドを無視していた。VM は値→ルートのフィールド走査フォールバック（`do_section` と同一規則）へ、AOT は式版ヘルパ `cg_loop_truthy_*`（実在フィールド走査で `cg_truthy`）を新規生成して解決。(6) NTTP が `.size` キーの base_key をルート型で解決せず、ループ内 `{{field.size}}` が `unknown_key` になる。`resolve_field_indices` に `.size` 終端キーの base_key 解決とセクション内での `root_fb_unproven` 設定を追加（`handle_emit_var_size` の root フォールバックと接続）。(7) 回帰テスト強化: `codegen_live_check.hpp` に明示期待値版 `live_expect_check`（VM を正としない同時誤り検出）と `live_error_check`（error_code 一致）を追加、`test_codegen_live` ターゲットを `-Wall -Wextra -Werror` でコンパイル（生成ヘッダの警告退化を回帰検出）。stride|skip / reverse|stride|skip / join("") / if loop.foo 実在フィールド / loop.parent.index == 0 / loop.index == loop.index / score == target を VM・NTTP・AOT live の 3 経路で回帰固定

## 2026-12-02

- `fix: loop.* セクションの else/loop.key/loop.parent.* 解決の三経路統一・NTTP 比較式の special 左辺保持・join 区切りの NTTP 伝播と trailing delimiter除去・forward_list 逆順 take_last・forward_list の .size 走査・生成コードの未使用引数警告` — 6 件を修正。(1) `{{#loop.is_first}}...{{else}}...{{/loop.is_first}}` が VM/NTTP で構文エラー、`{{#loop.key}}` が VM で構文エラー・NTTP で index セクションに誤解釈（化け）、`{{#loop.parent.is_first}}` が全経路で親メタデータ未解決だったため、VM コンパイラは全 loop.* at-section を `{{#if loop.X}}` と同一の emit_if 系命令列へ脱糖（else も既存 if 機構で一貫）、NTTP パーサも if_else チャンクへ脱糖し、`loop.parent.*` セクション/逆セクションは「親ループ実在時はメタデータ真偽・親が無ければ実在フィールド走査」のフォールバック規則を VM/AOT で統一（AOT は旧来の `emit_at_section` 経路も legacy バイトコード用に維持）。(2) NTTP `resolve_field_indices` の比較解析が LHS フィールド解決だけで打ち切っていたため `loop.index == 1` / `loop.index1 >= 2` / `loop.index > 0` 等が通常の真偽参照へ脱落していた。special 左辺（loop.* / loop.parent.* / this）でも比較情報（演算子・RHS）を保持し VM `handle_emit_if_cmp` と同一の評価に。(3) NTTP がセクションフィルタ `join("sep")` の区切り文字を `sec_ops` に渡していなかったため NTTP で区切りが出力されない。あわせて VM/AOT の join を「各要素の本体出力を一時バッファに受けて描画出力の間だけ区切りを挟む」方式に変更し、末尾要素が `{{#continue}}` しても trailing delimiter が出力されないようにした。(4) VM `do_section` の後方走査（`forward_iterable` 分岐）がウィンドウ上端ではなくコンテナ全長から走査を始めていたため `forward_list` の `reverse | take_last(2)` が `{1,2,3}` で `3,2`（期待 `2,1`）になる。ウィンドウ `[lo, hi)` を尊重。(5) `{{fl.size}}` が `forward_list` 等の size() を持たない iterable で 0 を出力し AOT は `.size()` 不在でコンパイル不能だったため、VM `handle_emit_var_size` に `forward_iterable` 走査フォールバックを追加、codegen ヘルパ `value_size` も同一規則に。(6) 生成 lambda の未使用引数が `-Wall -Wextra -Werror` でコンパイル不能だったため `[[maybe_unused]]` を付与。テストに at-section else / loop.key セクション / loop.parent メタセクション（VM・NTTP・AOT live）、NTTP 比較、join+continue（VM/NTTP）、forward_list（reverse|take_last / size）を追加し、旧 TLA 反例（else 非対応）と badbc 拒否ケースを仕様変更に合わせ更新

## 2026-12-02

- `fix: loop.key の全命令種別拒否・フィルタ引数クランプ・unordered コンテナ逆順の move-only 対応・forward_list 対応` — 4 件を修正。(1) `{{#if loop.key}}` が VM（キー有無の真偽）と異なる結果を出力していたため、`find_unsupported` で loop.key / loop.parent.key を emit・if・比較の右辺を含む全命令種別で拒否するように統一。(2) フィルタの負の take/skip 引数が `-1u` として生成されてウィンドウが破綻していたため VM `fold_section_ops` と同じく 0 にクランプ、複数 stride で `_st_take`/`_st_skip` を再宣言してコンパイル不能になっていたため VM 同様「最後の stride が有効」の単一定義に変更。(3) VM / NTTP の unordered map/set の逆順経路が `std::vector<pair>` / `std::vector<T>` に要素をコピーするため move-only 型でコンパイル不能だった（forward セクションも実体化の影響で失敗）。イテレータの vector へ変更し move-only 要素でも動作するように。(4) AOT が `std::forward_list` に存在しない `.size()` を生成して indexed / フィルタ / join セクションがコンパイル不能だったため、`cg_container_size` ヘルパ（size() が無いコンテナは begin()/end() で事前走査）を追加。テストに負引数・複数 stride・forward_list（indexed / take / join）の live ケースと、move-only 要素の unordered map/set セクションの Catch2 テスト、loop.key 拒否テスト（if / 比較右辺）を追加

- `fix: move-only 要素のフィルタセクションと loop.* セクションの実在フィールド解決を修正` — 4 件を修正。(1) フィルタ付きセクションの `cg_materialize` が要素を vector にコピーするため move-only 型（unique_ptr 等）でコンパイル不能だった。join のみ（またはフィルタなし）は `begin()`/`end()` を直接反復し、take/skip/take_last/skip_last/reverse/stride を含む非ランダムアクセスコンテナは `reserve` 済みの `std::vector<const_iterator>` に実体化（イテレータのみなので要素コピーなし）。ランダムアクセスは従来どおり添字。要素取得は `cg_elem_of` で map の `.second` 展開を維持。あわせて VM の join が vector_like（`v[0]` 持ち）コンテナのみセパレータを出力する仕様に AOT も一致。(2) section / inverted section が実在する `loop.parent.*` を既知メタデータとして無条件に falsy/truthy 処理していたため、VM と同じく value→root のフィールド走査で解決し、存在しない場合だけ従来の挙動にフォールバック（`falsy_special` の always-falsy 経路を削除）。(3) `{{loop.parent.key}}` / `{{loop.key}}` の AOT 未対応を README / SYNTAX に明記。(4) move-only 型の通常/join/reverse/take/stride、実在 `loop.parent.*` の section/inverted（明示期待値付き）、partial 内エラーの `error_code::unknown_key` 一致、map の明示出力、イテレータ＋カウンタ同時進行の構造検証をテストに追加

- `fix: NTTP の loop.parent 解決と codegen のループ文脈モデル・partial エラー伝播・O(n²) 走査を修正` — 6 件を修正。(1) Critical: コンパイル時コンパイラの `to_bytecode` が `is_loop_parent` を設定していなかったため、NTTP (`render<"...">`) の `loop.parent.*` が無出力になっていた。設定を追加し VM と同一の出力に。(2) codegen が `scope_depth_` から親ループの有無を推定していたため scalar/optional セクション内の `loop.parent.*` が VM と異なる結果になっていた。open_block に現在/親ループ文脈パラメータ（`_loopN`/`_looppN`）を分離して伝播し、dispatch がセクション種別ごとに正しい親を渡す（scalar/optional は外側ループを現在とし親はその親、string は新状態を作り親は外側の現在、コンテナは新状態を作り親は外側の現在）。optional セクションが空の loop 文脈を渡していた既存の不一致も修正。`emit_loop_parent_value` は親が非アクティブのとき VM と同じく値側フィールド走査へフォールバック。(3) partial 呼び出しの expected エラーが制御移動に変換されて欠落していたため、チャネル経由でルートまで伝播。(4) `{{loop.parent.key}}` が無条件の空文字出力になっていたため、map 反復キーは codegen 未対応として明示的に拒否（`find_unsupported`）。(5) map/list のインデックス付きセクションで毎回 `std::next(begin(), i)` を呼ぶ O(n²) 走査を、イテレータとカウンタの同時進行（インデックス付き）と `cg_materialize` による一括実体化（フィルタ付き）で O(n) に。(6) live テストに明示期待値・error_code 一致・NTTP の nested/scalar ループメタ検証を追加、badbc に `loop.parent.key` / `loop.key` の拒否テストを追加

## 2026-12-01

- `fix: map/list セクションのループメタ生成・raw/filter メタ解決・エラー伝播・pair 判別を修正` — 5 件の VM との不一致を修正。(1) `{{#config}}{{loop.index}}` 等の既知 loop メタが map/list 上で `container[_i]` を生成してコンパイル不能だったため、`cg_elem_at` ヘルパでランダムアクセス時のみ添字を使い、それ以外はイテレータ + カウンタで走査するように変更。あわせて map 系（key_type/mapped_type 持ち）セクションは `cg_elem_of` で mapped value を現在値として渡す（VM と同一、フィルタセクションも同様）。(2) `{{{loop.index}}}` / `{{loop.index | upper}}` / `{{loop.parent.size | upper}}` が `data.loop.index` や数値への文字列処理を生成していたため、raw・filter 経路を通常 emit と同じ解決規則へ接続（bare loop.* は値側フィールド走査のみ: raw は無出力、filter は unknown_key エラー。loop.parent.* の raw はメタデータ）。(3) ループ本体内の expected エラーが制御移動に変換されて欠落していたため、`control_slot` にエラー状態を追加し、body 呼び出し後にチャネル経由でルートまで伝播（`{{#items}}{{loop.foo | upper}}{{/items}}` が VM と同じくエラーになる）。(4) `cg_loop_get` が任意の pair を無条件に `.second` 扱いしていたためヘルパを廃止し、map 由来かどうかはコンテナ側（`cg_elem_of`）で判定。ルートに実在する `loop.parent.size` 等のフィールドへのフォールバックも復活（親ループ不在時は VM と同じく値側フィールド走査）。(5) map/list メタデータ・raw/filter メタ・vector-of-pair・エラーコード・NTTP 分類の回帰テストを追加

- `fix: 未解決 loop.* の制御伝播・探索規則・フィルタ経路と {{loop.parent.size}} の分類を修正` — 4 件の VM との不一致を修正。(1) 実在かつ falsy な `loop.foo` のセクション else 内の break/continue が callback ラムダ内で途切れて外側ループに伝播しなかったため、`cg_loop_get_*` を `decltype(auto)` 化し callback が `expected<bool>`（制御移動の有無）を返して呼び出し側で外側の return 文へ変換する構造に変更。(2) emit / `.size` の未解決 `loop.*` が VM より広く root までフォールバックしていたため値側のみの走査に限定（VM は loop_unknown の root_fallback を設定しない）。section / inverted は従来通り value→root。あわせて map セクションの要素が pair のまま走査されていたため `cg_loop_target` で mapped value を取り出す。(3) `{{loop.foo | upper}}` のフィルタ経路が `data.loop.foo` を直接生成してコンパイル不能だったため helper 経由に変更（未解決時は VM と同じ unknown_key エラー。ループ本体内では既存の partial と同じ規約でエラーを報告できないため打ち切り）。(4) `{{loop.parent.size}}` が汎用 `.size` サフィックス処理で `loop.parent` を剥がして無出力になっていたため、ランタイム / コンパイル時の両コンパイラで `loop.parent.size` を親メタデータ（lp_size）として先に分類。live テストに実在 loop.foo の break/continue 伝播・root のみの loop.foo（emit 無出力 / section は root 走査）・map の mapped value 走査・フィルタ・`loop.parent.size` の明示期待値 `2/2/2/2/2/2/` を追加

## 2026-11-30

- `fix: injamm_codegen が素の {{loop.parent}} と未解決 loop.* でコンパイル不能な data.loop.* を生成` — `{{loop.parent}}`（サフィックスなし）や `{{loop.foo}}` のような未解決 loop 属性は、VM では通常キーとして value→root のフィールド走査へフォールバックする（実在すれば emit/section/size で参照、無ければ emit 無出力・if/セクション偽・逆セクション本体実行）。codegen は `data.loop.parent` / `data.loop.foo` を直接生成してコンパイルできなかった。メイン emit 経路の `emit_litvar` / `emit_litvar_raw` が `emit_loop_parent_value` を経由していなかったことと、素の `loop.parent` を `loop.parent.size` にマップしていたことが原因。実在フィールドを失わないよう、未解決 loop.* は `cg_loop_get_*` ヘルパ（`if constexpr (requires { v.key; })` → ルート側 → absent）で解決するよう統一。あわせて `{{loop.foo.size}}` が `value_size(data.loop.foo)` を生成する経路と、map 等の非ランダムアクセスコンテナ上で `{{#if loop.foo}}` が `data.config[_i]` を生成する索引化を修正。badbc の forbidden ケースと live ケース（実在 loop.foo の emit/raw/size/section/inverted、map/list 上のネスト if）で回帰を固定

## 2026-11-29

- `fix: セクション {{else}} 内の partial 呼び出しで生成ヘッダがコンパイル不能だった問題` — call_partial のエラー伝播が else 本体ラムダ（`-> bool`）内でも `return;` を出力していたため、`{{#sec}}A{{else}}{{>p}}{{/sec}}` を含むテンプレートの生成ヘッダが GCC/Clang でコンパイルエラーになっていた。else ラムダ内では制御移動通知（`return true;`）を出力するように修正し、`partial_sec_else` live ケースで回帰を固定（生成ヘッダはビルド時にコンパイル検証される）

## 2026-11-26

- `fix: injamm_codegen の break/continue と loop.parent.* を VM と一致` — セクション本体内・partial 内・逆セクション本体内の break/continue が外側ラムダまで停止させていた挙動を修正。VM と同じくコンテナループ境界だけがフラグを消費し、スカラー/optional/逆セクション本体・partial・文字列セクションの guard は自身の本体のみを打ち切る。セクション `{{else}}`（VM では外側 executor にインライン展開）は bool 戻り値で外側へ伝播する。`{{loop.parent.*}}` の emit は親ループが無いとき何も出力せず、`{{#loop.parent.*}}` は常に偽、`{{^loop.parent.*}}` は常に本体を実行、非メタ `{{loop.parent.field}}` はコンパイル不能な `std::optional<int>{}` ではなく無出力にした。セクション `{{else}}` 内のネストしたセクション/条件が未定義のチャネル名を参照してコンパイル不能になる問題も、生成時の実チャネル解決へ揃えて修正
- `chore: codegen ヘルパと制御メタデータの整理` — `examples/codegen_bench/codegen_helpers.hpp` の `value_size` を test 側と同期し、`control_ownership` / `open_block` の未使用フィールド（runtime / root_expression / loop_context / loop_depth / parent_id / parent_channel）を削除

## 2026-11-25

- `fix: injamm_codegen の loop.parent.* 解決を全 emit 経路に拡張` — これまで比較系のみだった `loop.parent.index/index1/size` の親ループ解決を `emit_var` / `emit_var_raw` / `emit_litvar` / `emit_if*` / セクション判定 / nested partial まで統一。誤って `data.loop.parent` / `data.index` / `root.loop.parent` を生成する経路を除去し、badbc/live テストを拡張して回帰を固定
- `docs: Issue11 パリティ最終同期` — `injamm_codegen` 再生成結果を反映し、README/SYNTAX の AOT 説明を VM/NTTP と一致（break/continue の安全な生成境界、直接比較の右辺（変数/文字列）明記、文字列セクションは真なら 1 回評価、二段解決の既存規則を維持）させた

## 2026-11-24

- `fix: NTTP render がセクションの構文エラーを黙って無視していた問題` — TLA+ モデル検査（`tlaplus/`）が検出した VM/CT 不整合を修正。CT パーサの閉じタグ探索を VM (`compile_body_impl` の `expected_close` 検証) と同じスタック走査に揃え、`{{#a}}{{/b}}`（取り違え → `syntax_error`）、未閉鎖セクション（`unexpected_end`）、トップレベルの余分な閉じタグ（`stray closing tag`）が `engine<T>` と `render<>` の両方で同じエラーになる。`{{~/if~}}` 等チルダ付き閉じタグも VM の前処理と同じ意味で一致（旧 CT 実装は未閉鎖+閉じタグ無視の 2 バグが相殺して通っていた）
- `fix: VM 前処理 strip_bang_comments がコメント内の {{ }} を考慮せず最初の }} で切っていた問題` — `{{! {{name}} }}x` が engine で ` }}x`、NTTP render で `x` になる出力不一致を解消。CT パーサと同じネスト考慮のコメント終端判定に揃えた（差分プローブで検出、crosscheck テスト追加）
- `fix: VM がネスト内の mismatched closing tag を外側の unexpected_end で上書きしていた問題` — `{{#a}}{{#b}}{{/a}}` が engine で `unexpected_end`、NTTP render で `syntax_error` になるエラー種別の不一致を解消。`compile_section` / `compile_inverted` / `compile_body_impl` のエラー設定に first-wins ガードを追加し、SYNTAX.md どおり取り違え = `syntax_error` が最優先で報告される（差分プローブで検出、回帰テスト追加）
- `fix: トップレベル / loop.* 本体内の {{else}} の扱いが VM と NTTP で食い違う問題` — トップレベル `{{else}}` が engine で `syntax_error`(stray)、NTTP で `unknown_key` になる種別不一致、`{{#loop.index}}A{{else}}B{{/loop.index}}` が engine で `syntax_error`、NTTP で無エラーになる不一致を解消。CT メインパーサに else を stray 扱いでエラー化する分岐を追加
- `fix: {{~else~}}（チルダ付き else）が NTTP で else として認識されない問題` — `find_toplevel_else` がチルダ正規化を行っておらず、`{{#name}}a{{~else~}}b{{/name}}` が engine で成功・NTTP で `unknown_key` エラーになっていた。本体パースと同じチルダ正規化を追加
- `test: TLA+ 反例の回帰テストを追加` — `tests/test_injamm_tla_counterexample.cpp`（TLC が列挙した反例 `{{#a}}{{/b}}` / `{{#a}}` を回帰として固定）

## 2026-11-20

- `fix: injamm_codegen がスカラー/optional の逆セクション（{{^bool}} 等）でコンパイル不能なコードを生成する問題` — `value_empty` に bool/算術型/enum/optional/reflectable の分岐を追加し、VM (`do_inverted`) と同一の「空/偽のとき本体 1 回」判定を生成
- `fix: injamm_codegen がセクションの {{else}} で構文エラーになるコードを生成する問題` — `{{#section}}A{{else}}B{{/section}}` を本体ラムダ + else ラムダ + 空判定ディスパッチとして生成。ループ種別（フィルタ/インデックス参照）は `if (!value_empty(...))` 事前ガードで対応。逆セクションの `{{else}}` もラムダ構造に統一
- `fix: injamm_codegen が std::optional のセクションをコンテナ扱いしてコンパイル不能になる問題` — `codegen_optional_section_v` 分岐を追加し、VM と同じ `has_value()` → `*opt` をスコープに本体 1 回を生成
- `fix: injamm_codegen がループ内のグローバル partial をルート固定で解決する問題` — prefix 固有の内部 partial dispatcher `(<value>, <root>, <sink>)` を生成し、本体は「値 → ルート」の二段解決（`requires` 式）に。公開 `render_partial<P>(data, out)` のシグネチャは変更なし。ループ内の要素に無いキーのセクション/逆セクション/変数参照も同じ二段解決でルートへフォールバック
- `fix: injamm_codegen が -n オプションを無視する問題` — 名前空間が `generated` 固定だったのを `-n` 指定を反映するように修正（既定値は従来どおり `generated`）
- `fix: codegen partial の通常参照・ドットパス・フィルタ・条件が「現在値 → ルート」で統一されない問題` — partial バイトコードを二段解決メタデータ付きで保持し、simple VM/NTTP 高速パスも無効化。AOT の全参照 opcode、section filter/index fast path、VM の filtered 解決を同じ順序へ修正
- `fix: 生成ヘッダを同一 TU で使うと共通ヘルパ・partial dispatcher・include guard が衝突する問題` — 共通ヘルパを生成名前空間の外へ移し、ガードとキー名を一意な16進エンコードに変更。partial dispatcher は prefix 固有にし、公開 `render_partial` に未知名 fallback、同名 partial 選択用の `<prefix>_partial` を追加
- `fix: README 記載の injamm_codegen 長形式オプション` — `--input` / `--expr` / `--type` / `--output` / `--namespace` / `--prefix` / `--help` を CLI で受理
- `test: codegen ライブテスト（生成 → コンパイル → 実行 → VM 比較）を追加` — `test_codegen_live` がビルド時に各ケースのヘッダを `injamm_codegen` で生成するため、生成ヘッダが壊れているとビルドが失敗する。同梱 `render*.hpp` は `test_codegen/regenerate.sh` で再生成
- `fix: 生成コードの二段解決（値 → ルート フォールバック）が Clang / MSVC でコンパイルできない問題` — ジェネリックラムダ内の `if constexpr (requires { _item1.key; })` の破棄側（`data.key`）は、クロージャ構築時に実体化されて検証されるため、ルート型にキーが無いとコンパイルエラーになっていた（GCC は検証しないため検出漏れ）。キーごとの二段解決ヘルパ関数テンプレート（`cg_get_*`）を名前空間スコープに生成し（関数テンプレートの if constexpr は破棄側が遅延実体化される）、セクション ディスパッチの else 側はラムダのルート引数（`_rtN`）経由の依存式に変更
- `fix: MSVC 19.52 で NTTP render がコンパイルできない問題` — `ct_exec.hpp` の `ct_emit_var` が即時実行ラムダ内から外側関数の `constexpr` ローカル参照（`ref`）を参照していた。MSVC 19.52 はこれを定数評価で拒否する（19.51 は受理）。IIFE を constexpr 関数テンプレート `ct_key_has_dot` に置き換え
- `bench: codegen_bench に逆セクション / セクション else / optional セクション / ループ内 partial のワークロードを追加` — `render_d`〜`render_g`（`gen.sh` で再生成）。#10 対応の新旧コードジェネレーターでスループットを比較し、既存ケース（セクション/フィルタ/bool 出力）は誤差範囲、逆セクション・partial も ns/byte 正規化で劣化なしを確認

## 2026-11-19

- `fix: -fno-exceptions で format の幅/精度 > 65535 が SIGABRT する問題を修正` — 自家バリデータ (`is_valid_format_spec`) は通すが libstdc++ の `vformat` が `format_error`（no-exceptions では abort）を投げる幅/精度を事前に `invalid_format` として拒否
- `fix: numify / round の未検証 double→long long キャストによる UB と繰り上がり欠落` — `1e19 | numify` のゴミ出力・`1e19 | round` の符号消失を解消。numify は全体を `to_chars(fixed, prec)` で丸めてから整数部にカンマを挿入する方式に変更し、`1.9999999999` → `"2.000000"` のような繰り上がり欠落も修正（`codegen_helpers.hpp` の drift 実装も同期）
- `fix: {{#if x == y}} の変数右辺が常に 0 と比較されていた問題` — `compare_rhs_field_index` / `compare_rhs_text` を実行時に解決（value_ → ルート → ループ束縛）。数値/文字列/大小比較すべてが機能し、README の「右辺は変数」という記載に実装が追いついた
- `fix: {{^x}}（逆セクション）のみルートフォールバックが未実装だった問題` — `do_inverted` に `do_section` と同じ二段走査を追加。`{{#items}}{{^verbose}}...{{/verbose}}...{{/items}}` が `{{#if verbose}}` と同じ判定になる
- `fix: {{#count}}（数値/enum セクション）が常に偽扱いだった問題` — `do_section` に算術型/enum 分岐を追加し、`{{^count}}`・`{{#if count}}` と「非ゼロ = 真」で統一（SYNTAX.md §5 の記載通りに）
- `fix: {{#break}} 時に join の区切り文字が末尾に残る問題` — join 判定が break_flag を見る前に走っていたため `a, b, ` のようになるのが `a, b` に
- `fix: NTTP render が未知フィルタを黙って無視していた問題` — CT パーサで `unknown_filter` を `ct_bc.error` に記録（VM の `bc_compile` とパリティ）。`render<"{{name | zzz}}">` が engine と同じ `unknown_filter` エラーを返す
- `fix: 同一キー・フィルタ付きネストセクションで NTTP と VM のパースが食い違う問題` — CT 側の閉じタグ探索が `{{#key | filter}}` 形の同一キー開始タグを深さカウントに含めていなかった。`{{#items}}{{#items | reverse}}...` が両 API で一致。空白なしの `{{#key|filter}}` 形も開始タグとして扱うよう修正
- `fix: injamm_codegen が local partial を無音で欠落させる問題` — `{{#partialdef greet local}}...{{>greet}}` が VM では描画されるのに生成ヘッダから消えていた。dispatch に local も載せ同一経路で呼び出し
- `fix: injamm_codegen が bool/数値フィールドのセクションでコンパイル不能なコードを生成する問題` — スカラー値には range-for が成立しないため、`codegen_scalar_section_v` による `if constexpr` 分岐で VM と同じ「真なら 1 回」の if を生成。コンテナは従来どおり range-for（本体はセクションごとのラムダに 1 回だけ書き、両分岐から呼ぶ）
- `fix: injamm_codegen がセクション内の local partial をルート型で解決していた問題` — `{{#items}}{{#partialdef row local}}[{{n}}]{{/partialdef}}{{>row}}{{/items}}` がルート型に `n` を要求してコンパイル不能だった。ループ内の `local` partial には現在の要素を渡し、VM と同じ解決に（グローバル partial は従来どおりルート型）
- `fix: numify が文字列 "-0.0" を "-0" にしていた問題` — `-0.0` の符号ビットが `to_chars` の出力に残っていたため、0 を正規化（`codegen_helpers.hpp` の drift 実装も同期）
- `fix: injamm_codegen が {{@key}} / {{loop.key}} でコンパイル不能なヘッダを書き出す問題` — `data.@key` という不正メンバアクセスを生成したまま exit 0 だったのを、明確なエラーメッセージと非ゼロ終了で拒否
- `test: 上記の回帰テストを追加` — 変数右辺比較・逆セクションのルートフォールバック・数値セクション・join+break・numify/round の範囲外値・NTTP 未知フィルタ・同一キー+フィルタのパリティ（VM↔NTTP）、codegen の local partial / スカラー セクション / @key 拒否（badbc 拡張）

## 2026-11-18

- `fix: partial 本文のコンパイルエラーで custom_error_message が解放済みスタックを指す` — 子コンパイラの `error_ctx` を親へ伝播する際、`message` が partial 側 `template_storage` を指したままで、`extract_partials_impl` を抜けると未定義動作になっていた（ASan の stack-use-after-return で検出）。伝播時に親の `template_storage` 内の同一内容へ再束縛する
- `ci: sanitizer ジョブ（gcc/clang）を直列ビルドに` — ASan/UBSan では `tests/test_injamm.cpp` が 1 TU で 11–12GB 使うため、16GB ランナーの並列ビルドが OOM（exit 137）で落ちていた

## 2026-11-16

- `fix: -fno-exceptions で出力が推定容量を超えると切り詰められる問題を修正` — `hot_append` / `html_escape_append` の容量ガードが実行時にも働き、推定容量（リテラル×4＋var_ref×32）を超える出力が `out_of_memory` になるか、`emit_var_value` の戻り値が破棄されて成功扱いのまま切り詰められていた。実行時は `append` で伸長し、容量ガードは定数評価時のみに限定。長い変数・大量セクションの出力を回帰テスト化
- `fix: AOT 生成コードの if 条件を VM と一致` — `emit_if_or` / `emit_if_and` が右辺 (`operand3`) を無視していた問題と、`emit_if_filtered` が `"false"` / `"0"` を真と判定していた問題（反転分岐は死にコード）を修正
- `fix: injamm_codegen の .bc リーダを信頼境界として強化` — 巨大カウント/文字列長による abort・整数オーバーフロー・opcode/operand の範囲外アクセス・partial 再帰のスタックオーバーフローを、library loader と同じ上限（命令/リテラル/var_ref 1M、partial 1024、深さ 64、文字列 16MiB）と境界検証で拒否
- `fix: AOT ヘルパの LLONG_MIN 演算を VM と一致` — `filter_int_mod` / `filter_int_div` の `% -1` / `/ -1` で SIGFPE していた問題をガードし、`filter_int_bin` のバッファを 65 文字に拡大
- `fix: -fno-exceptions の不正フォーマットを abort ではなく invalid_format に` — `vformat` 前に書式指定子を検証
- `fix: HTML エスケープの single quote を AOT でも &#x27; に統一` — `--no-simd` 生成時のみ `&#39;` になっていたドリフトを解消
- `fix: バイトコード loader が literal_total_size を検証` — 改竄された巨大値による過大 reserve を拒否（stream/span 両パス）
- `fix: WASI ビルドで ctest が 0 件になる問題を修正` — `enable_testing()` を BUILD_TEST の外へ移動し、`BUILD_TEST=OFF` でも `no_exceptions_smoke` を実行可能に
- `fix: build.sh の POSIX 非準拠と STATIC フラグを修正` — `==` を `=` にし、STATIC に応じて vcpkg triplet を切り替え
- `chore: clang-tidy の readability-identifier-naming を有効化` — `Checks` 未登録で命名規約が未強制だった点と `portabilty-*` タイポを修正
- `test: 上記の回帰テストを追加` — no-exceptions の長い出力/不正 format/LLONG_MIN bin、AOT の論理条件・フィルタ条件・ヘルパ、壊れた .bc の拒否、fuzz に .bc loader を追加
- `docs: 例外なし・バイトコード・CMake オプションの記述を現状に同期` — 削除済み `ENABLE_WASI_MINIMAL` への参照、存在しない `injamm_bench_format`、fmt のプラットフォーム記述を修正
- `fix: partial 循環検出を全表記に拡張` — `{{>a}}`（空白なし）と `{{#partiallocal a}}` を検出対象に追加し、自己/相互参照を VM と同じくコンパイル時 `syntax_error`（"circular partial reference"）に
- `fix: NTTP の partial 循環・未定義参照をコンパイル時エラー化` — `render<Tmpl>` の partialdef 循環を consteval で検出し、外部レジストリ未定義の `{{> name}}` は `unknown_key`（名前付き）に。従来は実行時に空メッセージの `syntax_error` になっていた
- `fix: 未閉じ section / if の error position を開始タグ位置に` — 命令インデックスではなく `{{` のバイトオフセットを返す
- `fix: partialdef 抽出後も error position を元テンプレートと一致` — partialdef ブロックをテンプレートから除去せず `compile_body` が読み飛ばす方式に変更
- `fix: @var エラー位置を絶対オフセットに` — `undefined @var constant` / 循環エラーが元テンプレートの `@var(` 位置を指す
- `fix: 前処理後のエラー位置を元テンプレートへ逆変換` — コメント除去（`{{! }}` / `{# #}`）、タグ内空白除去、`{{#exists}}` 書換、`@var` 展開、partialdef 抽出の各変換にオフセットマップを持たせ、`error_ctx.position` が常に `bc_compile` 入力のバイトオフセットを指すように修正（partial 本文内のエラーも本文先頭オフセットを加算して変換）

## 2026-10-16

- `fix: バイトコード読み込みの信頼境界を強化` — loader の `is_simple` 整合性を検証し、`compare_operand_kind` / `section_filter_op_kind` / `string|int|float_filter` / `filter_flags` の値域検証を stream/span 両パスに追加
- `fix: 文字列フィルタのリソース増幅を抑制` — `repeat` を 10,000 回、`indent` 幅を 1,000 に制限
- `fix: `transform_exists_sections` の不正入力耐性を強化` — 空/複数トークンや空 stack を変換せず安全側に保持
- `docs: `invalid_utf8` を現行未使用として明記` — error_code/docs の契約ズレを整理
- `docs: 実行限界を README/SYNTAX に追記` — DoS 対策 caps を公開


## 2026-09-10

- `fix: 定数畳み込み if のスキップ経路が反転セクション {{^...}} を数えていなかった問題を修正` — `if 0` / `if 1` の到達不能節をテキスト走査でスキップする `skip_to_else_or_end` が depth を `#`・`/` のみで増減し `^` を無視していたため、`{{#if 0}}{{^items}}foo{{/items}}bar{{/if}}` のような有効なテンプレートが `syntax_error` でコンパイル不能になっていた（NTTP 側 `ct_parse` は `^` を追跡済みで、VM と挙動が食い違っていた）。skip 中も `^` を depth に算入して修正
- `fix: 閉じタグ名の不一致を構文エラー化` — ランタイムコンパイラが `{{/...}}` の名前を検証せず、`{{#user}}...{{/users}}` のような取り違えを黙って受理していた（`{{#flag}}A{{/items}}B` が `AB` を出力）。`compile_body_impl` に期待閉じ名を渡し、不一致は `syntax_error` に。NTTP パーサはキー一致で閉じタグを探すため、両エンジンの挙動が揃う
- `fix: 循環 partial をコンパイル時エラー化` — `{{#partialdef a}}{{#partial a}}{{/partialdef}}{{> a}}` のような自己/相互参照 partial がコンパイルを通過し、実行時に解決不能な `bc` を呼んで不可解な `syntax_error`（または無出力）になっていた。partial 依存グラフの DFS で back-edge を検出し `syntax_error` を返す（`{{#partial}}` / `{{> }}` 両形式）。`handle_call_partial` に partial 本体のコンパイルエラーを表面化するガードを追加し、`disassemble()` の未充填 partial エントリ参照も null 安全化

## 2026-09-08

- `feat: WASI 描画デモ injamm_wasi_render を追加し ctest を wasmtime 経由化` — bytecode→WASM 翻訳なしに VM ごと WASM 化できることの end-to-end 証明。`examples/wasi_render.cpp` は argv テンプレートを実行時コンパイルして固定デモデータ（section/if/filter/partial/escape）で描画する WASI 専用ターゲット（`BUILD_EXAMPLE=ON` かつ `CMAKE_SYSTEM_NAME=WASI` でのみビルド）。`CMakeLists.txt` は WASI 時に `CMAKE_CROSSCOMPILING_EMULATOR` を wasmtime に自動設定し `ctest --test-dir build-wasi` がそのまま通るように。代表 5 テンプレートで native/wasmtime のバイト一致を確認。README の wasip1 章に手順を追記（SYNTAX 変更なし）

## 2026-09-07

- `fix: wasip1/wasip2 で Catch2 が見つからず configure エラーになる問題を修正` — `vcpkg.json` が catch2 を `emscripten | !wasm32` に限定しているのに `CMakeLists.txt` が WASI でも `find_package(Catch2 CONFIG REQUIRED)` していたのが原因。WASI時は `injamm_tests` をスキップし Catch2 不要の `test_no_exceptions` のみビルドするようガード（`enable_testing()` は維持）。CI の wasip1/wasip2 ジョブと README の WASI 手順に `-DBUILD_TEST=OFF -DBUILD_EXAMPLE=OFF` を追加

## 2026-09-05

- `perf: mark cold OOM/format helpers gnu::cold to protect hot inline budget` — 粗粒度化後の wide 系 ~10% 残差を解析した結果、原因はホットパスの分岐ではなく TU 全体のインライン収支逼迫と判明（`--param=inline-unit-growth` 拡大で回復を確認）。`serialize_value.hpp` の cold 専用ヘルパ（`try_append_buf` / `oom_error` / `invalid_format_error` / `serialize_formatted`）に `[[gnu::cold]]` を付与し、マイクロベンチでベースラインに完全回復。全体でも総命令数 +0.7% で実質同等
- `feat: aggregate OOM handling at render boundary catch (coarse-guard redesign)` — append 毎の fallible 配管が描画系に 5〜15% の劣化を与えたため粗粒度ガードに再設計。ホット emit/serialize/filter を直接追記に戻し、OOM は `bc_execute` / `bc_execute_into` / `bc_execute_into_sink` の境界単一 `try/catch` で `out_of_memory` に集約（`invalid_format` のみ `expected` 伝播を維持）。`-fno-exceptions` 時の中間 OOM は trap に劣化（承認済み仕様）。境界は `bc_execute*` に置く（`injamm-sqlite3` が直接呼ぶため上位移動不可）。CI ゲートはホットパス try/catch 禁止に強化（`filters.hpp` はゼロ件を厳密検査）
- `docs: document no-runtime-exceptions guarantee` — 実行時パスは例外を送出せず OOM は `out_of_memory`（9）、不正フォーマットは `invalid_format`（10）を `expected` で返すことを README / SYNTAX のエラーコード表に追記。コンパイル時診断の `INJAMM_THROW` は維持。`test_noexcept` で検証、throw/try-catch の CI grep 検査あり

## 2026-09-02

- `fix: WASI minimal でも format / enum を有効化` — `std::format`/`fmt` は `-fno-exceptions` で `_GLIBCXX_THROW_OR_ABORT`/`assert_fail` にフォールバック、`enchantum` コア API (`to_string`/`cast`/`contains`) は `noexcept` のため例外なしでも動作する。`config.hpp` で `ENCHANTUM_THROW` を `injamm_trap` に差し替え（`INJAMM_NO_FMT`/`INJAMM_NO_ENUM_REGISTRY` は自動無効化しない）、`CMakeLists.txt` の `USE_FMT`/`ENABLE_ENUM` 自動無効化を撤廃、`vcpkg.json` の `enchantum` の `!wasm32` 制限を撤廃、`enum_io.hpp` に `config.hpp` インクルードを先行。README の WASI 制限表から `format`/`enum` 行を削除
- `ci: linux-wasi-minimal ジョブを wasi-sdk 34 + vcpkg `wasm32-wasip1` triplet でのビルドに移行` — `~/src/frozenchars` と同じ構成。`triplets/wasm32-wasip1.cmake`（chainload で `/opt/wasi-sdk` または `~/vm/wasi-sdk` を選択）を追加し `.gitignore` の `*.cmake` から除外。`vcpkg.json` の `catch2` を `emscripten | !wasm32` に限定（`enchantum` は WASI でも有効のため制限なし）。生成物が WebAssembly であることを `file` で検証
- `fix: wasm32 ビルドの阻害要因を除去` — glaze 7.8.3 の `atoi.hpp` が 32bit 非 MSVC で未修飾 `_umul128` を呼ぶため `config.hpp` に `__wasm__` 限定のグローバル `_umul128` シムを追加（上流修正後に削除）。`injamm_benchmark` / `injamm_codegen_bench` の `-march=native` を WASI / Emscripten では付与しないよう変更。`float_filter_name` に `round` の case を追加（-Wswitch 警告解消）
- `fix: 例外無効化を ENABLE_WASI_MINIMAL=ON のみに限定` — これまで通常ビルドも常時 `-fno-exceptions` にしていたが、`ENABLE_WASI_MINIMAL=OFF` では例外有効に戻し `USE_FMT`/`ENABLE_ENUM`/`BUILD_TEST`（Catch2）を有効化。`ENABLE_WASI_MINIMAL=ON` 時のみ `-fno-exceptions -fno-rtti` と `INJAMM_NO_EXCEPTIONS`/`INJAMM_WASI_MINIMAL` を付与し `USE_FMT`/`ENABLE_ENUM` を自動無効化、`BUILD_TEST` は `freestanding_smoke` のみに。`config.hpp` は `INJAMM_HAS_EXCEPTIONS` / `INJAMM_THROW` を条件分岐に戻し、`bytecode_io.hpp` の `try_reserve`/`try_assign` と `serialize_value.hpp` の `vformat` も `HAS_EXCEPTIONS` 分岐を復元。`INJAMM_NO_EXCEPTIONS` CMake オプションは削除。README のオプション表と「例外なし」章を「WASI minimal のみ」に修正
- `refactor: FROZENCHARS_WASI_MINIMAL に合わせ INJAMM_WASI_MINIMAL / ENABLE_WASI_MINIMAL に統一` — 一時的に `WASM_MINIMAL` へリネームしていたが `~/src/frozenchars` が `FROZENCHARS_WASI_MINIMAL` / `ENABLE_WASI_MINIMAL` のため `WASI_MINIMAL` に戻し、旧 `WASM` 別名は残さず完全置換
- `feat: 例外なし（-fno-exceptions / WASM freestanding）対応` — `config.hpp` に `INJAMM_HAS_EXCEPTIONS` / `INJAMM_THROW` / `injamm_trap()` を追加し、`__cpp_exceptions` 未定義時は自動で例外なしモードに切替。`ct_chunk.hpp` 16箇所・`ct_parse.hpp` 1箇所の `throw` を `INJAMM_THROW` に、`bytecode_io.hpp` の `vector::reserve` / `string::assign` の 15箇所 `try/catch` を `try_reserve` / `try_assign` ヘルパ（`INJAMM_HAS_EXCEPTIONS` 分岐、例外なし時は `max_size` チェック）に集約（例外あり時の挙動は維持、catch 本体は 3 ヘルパ内に集約）。`serialize_value.hpp` の `vformat` 2箇所も `INJAMM_HAS_EXCEPTIONS` 分岐。CMake に `option(INJAMM_NO_EXCEPTIONS)` を追加し `INTERFACE` で `-fno-exceptions -fno-rtti` / `INJAMM_NO_EXCEPTIONS` 定義を付与（`INJAMM_NO_EXCEPTIONS=ON` 時は Catch2 要求のため `BUILD_TEST` を自動 OFF、freestanding_smoke は維持）。`INJAMM_NO_EXCEPTIONS` 下では NTTP 溢れ診断が `trap/abort` に劣化、`vector::reserve` OOM は `trap`（不正バイト列の多くは事前 `max_*` で `syntax_error`）。README に「例外なし（WASM freestanding）対応」章を追加

## 2026-09-01

- `fix: emscripten で FREESTANDING モードが誤自動検出される問題を修正` — emscripten は `__wasm__` 定義かつ `__wasi__` 未定義のため `config.hpp` の自動検出が発火し、CI の emscripten ジョブで ostream 版バイトコード I/O と `error_code` の `operator<<` が除外されて `test_injamm.cpp` がコンパイルエラーになっていた。`__EMSCRIPTEN__` 定義時はホスト環境（完全な libc++）として自動検出対象外に変更。wasm32-unknown-unknown（`__wasm__` のみ）の自動検出と `ENABLE_WASI_MINIMAL` / `INJAMM_WASI_MINIMAL` 明示指定は従来どおり
- `feat: wasm32-unknown-unknown 用の FREESTANDING モードを追加` — `config.hpp` を新設し、wasm32-unknown-unknown（`__wasm__` 定義かつ `__wasi__` 未定義）で `INJAMM_WASI_MINIMAL` を自動有効化。CMake オプション `ENABLE_WASI_MINIMAL` でも明示制御可能。有効時は `INJAMM_NO_BYTECODE_IO`（`<istream>`/`<ostream>` 版バイトコード I/O 除外、span 版は維持）/ `INJAMM_NO_CHRONO`（time_point シリアライズ除外、`is_chrono_time_point_v` 常に false で if-constexpr 分岐が消滅）/ `INJAMM_NO_FMT`（`<format>`/`fmt` 版 format フィルタ除外、no-op スタブで呼び出し箇所はコンパイル可能）/ `INJAMM_NO_ENUM_REGISTRY` が連動して ON。NTTP render / engine VM / 文字列フィルタ / セクション・if・loop / glaze フィールド解決は freestanding でも使用可能。README に「Freestanding 対応」章を追加

## 2026-08-31

- `bench: bench_format に runtime (engine VM) 計測を全ケース追加` — 1 var string/int/double, 2 vars ×3, 10 vars で `engine<T>`（VM dispatch）も併計測。NTTP は `ct_exec.hpp` の専用アンロールで VM より 1.5–3.2 倍高速（10 vars 3.15x）なことを定量化。`USE_CASES.md §6` を NTTP vs format / engine vs format / NTTP vs engine の 3 表に再構成し、`docs/bench_format_2026-08-31.md` を追加（`2026-08-30` の 7回中央値は保持）

## 2026-08-30

- `feat: 親スタック解決（Mustache 互換の暗黙参照）を追加` — セクション本体内の変数参照を「現在要素 → 内側のセクション → ルート」の順で**コンパイル時**に解決。実行時コストはゼロ（明示 `{{root.field}}` と同一のホットパス、ベンチで同等〜同等以上を確認）。VM は実証済みルート参照で要素走査をスキップ、NTTP は未実証モードで要素走査後にルート走査、codegen はルート直接アクセスを生成。制限: 型不明コンテキスト（map 要素等）内では暗黙解決なし、ネストしたルートパス/外側セクション要素への暗黙参照は engine<T> のみ。バイトコード形式を v6 に更新（root_fallback フラグ追加）
- `docs: README 冒頭を 2→3 API に修正し AOT コード生成（injamm_codegen）を追記、CLI 章を injamm_bc/injamm_codegen 統合に再構成、AGENTS.md も同期`

## 2026-08-27

- `perf: 4施策適用(literal coalesce + strip/exists 早期 return + html_escape_into の冗長 string_view 構築削除)` — 11行追加/1行変更で VM 経路を -3〜-12% 改善。`multi_filter -11.96%`, `BC nested_2level -6.85%`, `NTTP nested_3level -6.61%`, `NTTP wide partial -9.28%`, `engine render reuse buffer -8.61%` 他。詳細: `docs/perf_proposal_2026-08-27.md`

## 2026-08-22

- `urlencode` フィルタを追加（RFC 3986 percent エンコード、engine<T> / NTTP 両対応）
- `loop.is_even` / `loop.is_odd` を追加（zebra ストライプ用、`{{loop.is_even}}` 変数出力・`{{#loop.is_even}}` セクション・`{{^loop.is_even}}` 逆セクション・`{{#if loop.is_even}}` 条件式のすべてに対応、`loop.parent.*` 版も含む）

## 2026-08-18

- `strip` / `lstrip` / `rstrip` フィルタを追加（`trim` / `ltrim` / `rtrim` の別名）
- `trim` / `ltrim` / `rtrim` を Python 準拠の空白セット（space/tab/LF/CR/VT/FF）対応に拡張し、`trim("xy")` 形式の文字集合引数をサポート（※従来はスペースとタブのみ除去）

## 2026-07-05

- `7afab40` clang でのコンパイルエラーを修正

## 2026-07-04

- `eaf5f7c` パフォーマンス改善: リザーブ見積もりの精度向上と静的ディスパッチ化 / 高速パス最適化とバッファ再利用 API の追加

## 2026-07-03

- `67d57b5` if の条件文が定数評価できる場合にスキップする最適化を追加
- `274ff8a` Partial Template ライクな機能を追加

## 2026-06-30

- `28e2e15` injamm::sqlite3 に未実装だった内容を追加

## 2026-06-27

- `a53eb5d` enum サポート

## 2026-06-26

- `f39094a` engine のデフォルトコンストラクタを無効化
- `786e48b` オペコード探索の範囲外アクセスチェックを追加
- `81d648e` injamm::bind の引数なし命名を value から _ に変更
- `039de03` std::make_unique を外して微高速化
- `6a9918d` 文字列→整数変換のオーバーフロー対応
- `35a8f11` HTML エスケープ文字に対応
- `21464fa` 文字列内のエスケープ文字に対応

## 2026-06-25

- `81ba3ce` セクションに {{else}} を追加
- `7f5e3c5` 比較演算子・論理演算子・loop.parent.* を追加

## 2026-06-24

- `6e742ea` コンテナを直接変数にバインドする injamm::bind を追加
- `904df7f` 数値フィルター用の四則演算を追加
- `4a5c109` upstream で追加したフィルターを injamm-ext-sqlite3 に追加
- `e034bdc` 長さを返す .size に対応

## 2026-06-22

- `d1ca603` fmt を依存関係から削除

## 2026-06-21

- `3ec3f54` コンパイル時の異常系処理対応
- `28d46af` 数値パースの高速化とフィルター種別の拡充
- `87aa502` clang が frozenchars で動かない問題への対応

## 2026-06-20

- `6465181` injamm-sqlite3: sqlite3_stmt を直接レンダリングする別ライブラリを追加
- `3165937` injamm-sqlite3: コードレビュー修正を適用
- `cc1a4fa` パフォーマンス改善提案を実装
- `d103336` 配列へのインデックスアクセスを可能に

## 2026-06-18

- `a222c7a` @size, コメントフォーマット追加、#exists、比較演算子、{{~~}}、replace フィルタを実装
- `b7ea3fc` @index/@first/@last/@key を loop.* にリネーム (inja 互換)
- `9db4755` パス探索の性能向上

## 2026-06-17

- `e87fe6b` テンプレート内のコメントに対応
- `adb7620` @index1 に対応
- `ffe847b` trim_blocks / lstrip_blocks 機能を追加

## 2026-06-16

- `1b916b1` frozenchars がある場合、FrozenString を NTTP のテンプレート引数に指定可能に
- `b813420` @var の循環参照を防ぐ仕組みを追加

## 2026-06-12

- `9c35a15` ct_bytecode, string_ref, builder, to_bytecode を追加
- `c0e798d` ct_chunks_to_bytecode を render<> に組み込み
- `83ddb82` リテラルチャンクのコンパイル (emit_literal)
- `6200491` プレースホルダのコンパイル (emit_var/emit_litvar + @root.field)
- `47ff4c2` セクション/逆セクションのコンパイル (emit_section/emit_inverted)
- `37db45c` at_var/at_section のコンパイル
- `4f6ef9a` if/else のコンパイル (emit_if/emit_else/emit_endif)
- `d68d3c8` フィルター、break, continue のバイトコードコンパイル
- `4dad556` ct_render.hpp を削除、NTTP が CT バイトコード + VM エグゼキュータを使用するように変更
- `5f27b7c` NTTP の Bytecode を static 保持して高速化
- `cfce524` バイトコード実行の最適化
- `d63a19c` html_escape と filter を高速化

## 2026-06-11

- `7d4fdb8` ne, gt, gte, lt, lte 演算子を追加

## 2026-06-10

- `8db6882` @var プリプロセッシングユーティリティを追加
- `2765cfd` @var が {{{}}}  raw タグ内でも展開されるように修正
- `0405fe6` ConstMap 対応の bc_compile オーバーロードと error_ctx フィールドを bytecode 構造体に追加
- `8be815f` engine&lt;T&gt; に map ライクなコンストラクタとエラーチェックを追加
- `9f54087` @var(name) 展開対応の NTTP render オーバーロードを追加

## 2026-06-09

- `2ffa806` 実数用のフィルターを追加、include のヘッダ構成を整理
- `1c985de` bc_template を engine に変更
- `88d9dd4` 条件に filter を適用できる if を追加
- `b4672ec` 負の数の2進数表示を修正
- `abd4b06` セクションでの @変数指定に対応
- `e7cbe40` 不正なフィルターにエラーを返すようにした
- `66b2133` 並列レンダリングを考慮してレンダー時のフィルター処理用バッファを bc_executor 内に持たないようにした
- `37bd698` std::optional 対応
- `a3f3374` break, continue を追加
- `e8a8e34` NTTP 版に不足していた機能を追加
- `39c38f4` バイトコード出力機能を追加した
- `685d87c` zerofill フィルターを追加
- `08e347d` continue_flag のリセット漏れに対応
- `6f22321` double 版の abs, neg で to_chars を利用するように
- `349bc73` 一度に連結できるフィルターの最大数を超過した場合にエラーメッセージを出すように
- `3ef2db8` parse_into を失敗した場合にエラーメッセージに詳細情報を含めるようにした
- `da93687` filter を外出しにして、Bytecode と NTTP でフィルターの実装を共通化
- `b172811` abs/neg が LLONG_MIN を正しく評価できない問題を修正
- `03dba13` ゼロ除算に対応
- `a64bbb0` std::map ライクなデータ対応
- `a508a98` std::set ライクなデータ対応

## 2026-06-08

- `ab75ecc` initial commit
- `00af247` @root, @key を追加
- `3c9cc83` 色々加工用関数を追加
