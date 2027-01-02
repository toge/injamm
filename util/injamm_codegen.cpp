/**
 * @file injamm_codegen.cpp
 * @brief バイトコード(.bc)またはテンプレート文字列から C++ レンダリング関数を生成する
 *
 * @details このツールはバイトコードファイルまたはテンプレート文字列を元に、
 *          glaze に依存しない C++ テンプレート関数を生成する。
 *          生成された関数は直接フィールドアクセスにより高速にレンダリングを行う。
 *          テンプレート文字列から生成する場合は、内部で engine によるコンパイルと
 *          バイトコードシリアライズを経由して既存のコードジェネレータに受け渡す。
 *
 *          用法: injamm_codegen (-i <input.bc> | -e <template>) -t <Type> -o <output.hpp>
 *
 * @note 生成されるコードは以下の機能に対応している:
 *       - 変数展開 ({/{{var}}})
 *       - HTML エスケープ ({/{{var}}} vs {{{{var}}}})
 *       - セクション ({/{#section}...{/section}})
 *       - 条件分岐 ({/{#if cond}...{else}...{/if}})
 *       - 比較演算 ({/{#if x > 100}})
 *       - フィルタ ({/{var|upper}}, {/{var|lower}}, etc.)
 *       - ループ変数 ({/{@index}}, {/{@first}}, {/{@last}})
 */

#include <array>
#include <cctype>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <functional>
#include <iostream>
#include <limits>
#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <set>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include <injamm/bytecode_fwd.hpp>
#include <injamm/bytecode_io.hpp>

/**
 * @brief -e オプションによるテンプレート文字列からの直接コード生成のために必要
 * @details engine<DummyCtx> によるテンプレートコンパイルおよび save_bytecode による
 *          バイトコードシリアライズに必要な関数・型を提供する。
 *          従来の -i オプション（.bc ファイル入力）では不要だが、単一バイナリとして
 *          両方のパスをサポートするためにインクルードする。
 */
#include "injamm.hpp"

// ============================================================
// バイトコード定義（glaze 非依存の最小限の型）
// ============================================================

namespace bc {

using opcode = injamm::detail::bc_opcode;

/**
 * @brief 中間命令
 * @details オペコードと最大 3 つのオペランドからなる中間表現。
 *          operand: リテラルインデックスまたはジャンプ先オフセット
 *          operand2: 変数参照インデックス
 *          operand3: else_target（else 本体開始、0 = なし）
 */
struct instruction {
  opcode op;              /**< オペコード */
  std::uint32_t operand = 0;   /**< オペランド 1 */
  std::uint32_t operand2 = 0;  /**< オペランド 2（変数参照インデックス） */
  std::uint32_t operand3 = 0;  /**< オペランド 3（ジャンプ先） */
};

/** @brief 文字列フィルタエントリ */
struct string_filter_entry {
  std::uint8_t filter;    /**< フィルタの種別 */
  std::int32_t arg1 = 0;  /**< 第 1 引数 */
  std::int32_t arg2 = 0;  /**< 第 2 引数 */
  std::string str_arg1;   /**< 文字列引数 1 */
  std::string str_arg2;   /**< 文字列引数 2 */
};

/** @brief 整数フィルタエントリ */
struct int_filter_entry {
  std::uint8_t filter;    /**< フィルタの種別 */
  std::int32_t arg = 0;   /**< 引数 */
};

/** @brief 実数フィルタエントリ */
struct float_filter_entry {
  std::uint8_t filter;    /**< フィルタの種別 */
  std::int32_t arg = 0;   /**< 引数 */
};

/**
 * @brief 変数参照テーブルエントリ
 * @details テンプレート内の変数参照を表す。ドット区切りパス、
 *          フィルタチェーン、比較演算情報を保持する。
 */
struct var_ref {
  std::string key;                        /**< 変数名 */
  bool has_dot = false;                   /**< ドット区切りパス（ネスト）を持つか */
  bool is_loop_parent = false;            /**< loop.parent. 始まりか */
  std::uint8_t root_fallback = injamm::detail::root_fb_none; /**< ルート型フォールバックモード（v6） */
  std::uint8_t compare_rhs_kind = 0;      /**< 比較の右オペランド種別 */
  std::string compare_rhs_text;           /**< 右オペランド文字列 */
  bool compare_rhs_has_dot = false;       /**< 右オペランドがドット区切りパスか */
  bool compare_rhs_root = false;          /**< 右オペランドが明示 root.X（値側を走査しない） */
  double compare_rhs_float = 0.0;         /**< 右オペランドの浮動小数リテラル値（float_literal 用） */
  std::uint8_t filter_flags = 0;          /**< フィルタ特殊フラグ */
  bool is_size_ref = false;               /**< .size 専用オペランド（key = base キー） */
  bool binding_first = false;             /**< コンパイル時実証済みの束縛優先フラグ */
  bool is_explicit_root = false;          /**< 明示 root.X（partial 内でも値側へフォールバックしない） */
  /** @brief セクションフィルタパイプライン */
  struct section_op {
    injamm::detail::section_filter_op_kind kind = injamm::detail::section_filter_op_kind::reverse;
    std::int32_t arg = 0;   /**< take/skip/take_last/skip_last の引数、stride の取得数 */
    std::int32_t arg2 = 0;  /**< stride のスキップ数 */
    std::string_view str_arg1; /**< join の separator 文字列 */
  };
  static constexpr std::uint8_t max_section_ops = 4;
  std::array<section_op, max_section_ops> section_ops{};
  std::uint8_t section_op_count = 0;
  std::vector<string_filter_entry> filters;     /**< 文字列フィルタチェーン */
  std::vector<int_filter_entry> int_filters;    /**< 整数フィルタチェーン */
  std::vector<float_filter_entry> float_filters; /**< 実数フィルタチェーン */
};

/** @brief 名前付き partial エントリ */
struct partial_entry {
  std::string name;           /**< partial 名 */
  bool local = false;         /**< local partial の場合 true */
  std::unique_ptr<struct bytecode> bc; /**< プリコンパイル済みバイトコード */
};

/**
 * @brief コンパイル済みバイトコード
 * @details 命令列、リテラルテーブル、変数参照テーブルを保持する。
 */
struct bytecode {
  bool is_simple = false;             /**< 単純テンプレートフラグ */
  std::uint64_t literal_total_size = 0; /**< 全リテラルの合計サイズ */
  std::vector<instruction> instructions;  /**< 命令列 */
  std::vector<std::string> literals;      /**< リテラル文字列テーブル */
  std::vector<var_ref> var_refs;          /**< 変数参照テーブル */
  std::vector<partial_entry> partial_entries; /**< partial エントリ */
};

} // namespace bc

// ============================================================
// バイナリパーサー
// ============================================================
// バイトコード読み込み（v7: ライブラリの load_bytecode に委譲し、
// stream/span/codegen CLI の 3 reader が同一の検証規則を共有する。
// 旧 CLI 独立リーダ（bc:: ミラー型への直接パース + validate_bytecode）は削除）
// ============================================================

// ============================================================
// C++ コードジェネレーター
// ============================================================

/**
 * @brief バイトコードから C++ レンダリング関数を生成するクラス
 * @details バイトコードの命令列を走査し、各オペコードに対応する C++ コードを
 *          生成する。生成される関数は glaze に非依存で、直接フィールドアクセス
 *          による高速なレンダリングが可能。
 */
class code_generator {
  std::string type_name_;      /**< データ型名 */
  std::string namespace_;      /**< 生成コードの名前空間 */
  std::string func_prefix_;    /**< 関数名プレフィックス（空なら "render"） */
  bool no_simd_ = false;       /**< SIMD命令を生成しない */
  int indent_ = 0;             /**現在のインデントレベル */
  int scope_depth_ = 0;        /**< 現在の値スコープ深度（VM ループ深度とは異なる） */
  bool in_partial_ = false;    /**< partial 本体の生成中（値スコープ式が value、ルート式が root） */
  /**< インデックス形式（_iN/_sizeN）が必要な emit_section 命令 */
  std::unordered_set<const bc::instruction*> index_loops_;
  /**< collect_two_stage_keys のメタデータ走査で発見したインデックス形式ループ */
  std::unordered_set<const bc::instruction*> metadata_index_loops_;
  enum class block_syntax_kind { section, inverted, condition, at_condition, top_level };
  enum class block_phase { main, else_body };

  struct control_ownership {
    block_syntax_kind syntax = block_syntax_kind::top_level;
    int id = 0;
    std::string local_channel;
  };

  std::unordered_map<const bc::instruction*, control_ownership> control_ownership_;
  int next_control_id_ = 0;

  /** @brief セクション本体・else で必要な制御通知（静的解析結果） */
  struct section_control_needs {
    bool break_requested = false;
    bool continue_requested = false;
    bool failed = false;

    [[nodiscard]] constexpr bool any() const noexcept {
      return break_requested || continue_requested || failed;
    }
  };

  /** @brief バイトコード本体が実行時エラー / break / continue を起こし得るかの解析結果 */
  struct bytecode_effects {
    bool failed = false;
    bool break_requested = false;
    bool continue_requested = false;
  };

  /** @brief セクション / 逆セクション開始命令ごとの制御通知要否 */
  std::unordered_map<const bc::instruction*, section_control_needs> section_needs_;
  /** @brief バイトコード本体の制御影響のメモ化キャッシュ */
  std::unordered_map<const bc::bytecode*, bytecode_effects> effects_cache_;
  std::unordered_set<const bc::bytecode*> effects_visiting_;

  /** @brief emit_end/emit_endif で閉じる構文ブロック */
  struct open_block {
    block_syntax_kind syntax = block_syntax_kind::condition;
    block_phase phase = block_phase::main;
    int control_id = 0;
    std::string local_control;
    std::string parent_control;
    std::string access;   /**< scalar_section/inverted: セクション対象のアクセス式 */
    std::string container_access; /**< フィルタ済みコンテナの値/ルート二段解決式 */
    int         idx = 0;  /**< scalar_section: 本体の _itemN の N（スコープ解決に使うループ深度） */
    int         seq = 0;  /**< scalar_section/inverted: 本体ラムダ名の連番（兄弟セクションで衝突させない） */
    int         else_seq = 0;  /**< {{else}} 本体ラムダ名の連番（else なしは 0） */
    std::string two_stage_key; /**< 二段解決の対象キー（空なら二段解決なし。ディスパッチのガードに使う） */
    bool        root_param = false;    /**< 本体ラムダがルート引数（_rtN）を持つ */
    bool        else_root_param = false; /**< else ラムダがルート引数（_rtN）を持つ */
    std::string call_root;  /**< ラムダに入る前のルート式（呼び出し引数と復元に使う） */
    std::string call_loop;  /**< ラムダに入る前の VM ループ情報 */
    std::string call_value; /**< ラムダに入る前の現在値式（未解決 loop.* の field 走査に使う） */
    std::string binding_name; /**< セクション束縛名（VM ls.binding_name と同一。{{#items}} 内の items.n 解決に使う） */
    std::string loop_expr;   /**< 本体ラムダの現在ループ文脈パラメータ名（ループ文脈を作らない block は空） */
    std::string parent_expr; /**< 本体ラムダの親ループ文脈パラメータ名（loop.parent.* の解決に使う） */
    bool        indexed = false; /**< コンテナ分岐で index/size を生成する必要がある */
    const bc::instruction* inst = nullptr; /**< 開始命令（マーキング参照用） */
    bool filtered = false;
  };
  int lambda_seq_ = 0; /**< 本体ラムダ名の連番 */
  std::vector<open_block> open_blocks_;
  std::set<std::string> two_stage_keys_; /**< 二段解決ヘルパを生成するキー一覧（昇順） */
  std::set<std::string> loop_unknown_keys_; /**< 未解決 loop.* の field 走査ヘルパを生成するキー一覧（昇順） */
  /** Glaze メンバ名オーバーライド対応用のフィールドセグメント / パス一覧 */
  mutable std::set<std::string> field_segments_;
  mutable std::set<std::string> field_paths_;
  /** ループ束縛ヘルパ（cg_bind_*）を生成する (束縛名, 完全キー) 一覧。const 参照経由で収集するため mutable */
  mutable std::set<std::pair<std::string, std::string>> binding_keys_;
  std::set<const bc::instruction*> root_param_main_;   /**< 本体ラムダにルート引数が必要なセクション */
  std::set<const bc::instruction*> root_param_else_;   /**< else ラムダにルート引数が必要なセクション */
  std::set<const bc::instruction*> root_param_inv_;    /**< 本体ラムダにルート引数が必要な逆セクション */
  std::string cur_root_; /**< 現在のラムダ階層でのルート式（空なら root_expr()） */
  /** partial 本体ノード（グローバル dispatch ID 順）と、各親 bytecode のオペランド→ID 対応 */
  std::vector<bc::bytecode const*> partial_nodes_;
  std::unordered_map<bc::bytecode const*, std::vector<std::size_t>> partial_target_ids_;

  static constexpr std::size_t no_partial_target() noexcept { return std::numeric_limits<std::size_t>::max(); }

  /** 親 bytecode の call_partial オペランドから取り出した partial 本体の dispatch ID */
  std::size_t partial_target_id(bc::bytecode const& owner, std::uint32_t operand) const {
    auto it = partial_target_ids_.find(&owner);
    if (it == partial_target_ids_.end() || operand >= it->second.size()) return no_partial_target();
    return it->second[operand];
  }

  /** @brief 現在の生成位置でルートを参照する式を返す
   *  @details ルート引数付きラムダ内ではその引数（_rtN）、それ以外は data / root。 */
  std::string root_for_emit() const { return cur_root_.empty() ? root_expr() : cur_root_; }
  /** @brief 現在の VM ループ情報を参照する生成式
   *  @details ループ文脈を持つ block（セクション）のパラメータを内側から探す。
   *          条件/逆セクションは VM でループ状態を作らないためパラメータを持たない。 */
  std::string loop_context_expr() const {
    for (auto it = open_blocks_.rbegin(); it != open_blocks_.rend(); ++it) {
      /** {{else}} 本体は外側スコープで生成されるため、自セクションのパラメータは参照しない */
      if (!it->loop_expr.empty() && it->phase == block_phase::main) return it->loop_expr;
    }
    return in_partial_ ? "_loop" : "codegen_loop_context{}";
  }

  std::string active_control_channel() const {
    for (auto it = open_blocks_.rbegin(); it != open_blocks_.rend(); ++it) {
      if (!it->local_control.empty()) return it->local_control;
    }
    return "_root_control";
  }

  bool in_control_lambda() const {
    for (auto const& block : open_blocks_) {
      if (block.syntax == block_syntax_kind::section ||
          block.syntax == block_syntax_kind::inverted) {
        return true;
      }
    }
    return false;
  }

  /** @brief 直近のセクション/逆セクションがセクション {{else}} ラムダ内か */
  bool in_else_body_lambda() const {
    for (auto it = open_blocks_.rbegin(); it != open_blocks_.rend(); ++it) {
      if (it->syntax == block_syntax_kind::section ||
          it->syntax == block_syntax_kind::inverted) {
        return it->syntax == block_syntax_kind::section && it->phase == block_phase::else_body;
      }
    }
    return false;
  }

  /** @brief 現在の生成位置から制御移動する return 文
   *  @details 未解決 loop.* の dispatch callback 内では callback を抜ける必要があるため、
   *          「制御移動したか」を意味する return true; を返す（呼び出し側で外側へ伝播）。 */
  std::string control_return_statement() const {
    if (in_loop_unknown_dispatch_) return "return true;";
    if (in_else_body_lambda()) return "return true;";
    return in_control_lambda() ? "return;" : "return {};";
  }

  /** @brief callback / フィルタのエラー（expected）を外側へ伝播する return 文
   *  @details ループ本体（void ラムダ）内ではエラーをチャネルに記録して return し、
   *          呼び出し側の dispatch がチャネルをチェックしてルートまで伝播する。 */
  std::string error_return_statement(std::string const& stat) const {
    if (in_loop_unknown_dispatch_) return "return std::unexpected(" + stat + ".error());";
    if (in_else_body_lambda()) {
      auto const ch = active_control_channel();
      return "{ " + ch + ".failed = true; " + ch + ".error = " + stat + ".error(); return true; }";
    }
    if (in_control_lambda()) {
      auto const ch = active_control_channel();
      return "{ " + ch + ".failed = true; " + ch + ".error = " + stat + ".error(); return; }";
    }
    return "return std::unexpected(" + stat + ".error());";
  }

  /** @brief expected を返すフィルタ呼び出し結果をエラー時に伝播する */
  void emit_expected_check(std::string const& result, bool inside_expected_lambda = false) {
    if (inside_expected_lambda) {
      emit("if (!" + result + ") return std::unexpected(" + result + ".error());");
    } else {
      emit("if (!" + result + ") " + error_return_statement(result));
    }
  }

  /** @brief チャネルに記録されたエラーを外側へ伝播する文を出力する */
  void emit_error_propagate(std::string const& ch) {
    if (in_loop_unknown_dispatch_) {
      emit("if (" + ch + ".failed) return std::unexpected(" + ch + ".error);");
      return;
    }
    if (in_else_body_lambda()) {
      auto const outer = active_control_channel();
      if (outer == ch) {
        emit("if (" + ch + ".failed) return true;");
      } else {
        emit("if (" + ch + ".failed) { " + outer + ".failed = true; " + outer + ".error = " +
             ch + ".error; return true; }");
      }
      return;
    }
    if (in_control_lambda()) {
      auto const outer = active_control_channel();
      if (outer == ch) {
        emit("if (" + ch + ".failed) return;");
      } else {
        emit("if (" + ch + ".failed) { " + outer + ".failed = true; " + outer + ".error = " +
             ch + ".error; return; }");
      }
      return;
    }
    emit("if (" + ch + ".failed) return std::unexpected(" + ch + ".error);");
  }

  /** @brief セクション {{else}} 本体が制御移動したかを呼び出し元へ伝播する
   *  @details VM のセクション else は外側 executor にインライン展開されるため、
   *          else 内の break/continue は外側ラムダからの return になる。
   *          else 本体内でエラーが発生した場合はチャネルに記録されているため、
   *          制御移動より先にエラーを伝播する。 */
  void emit_else_propagate(std::string const& call) {
    emit("if (" + call + ") {");
    ++indent_;
    emit_error_propagate(active_control_channel());
    emit(control_return_statement());
    --indent_;
    emit("}");
  }

  std::string unsupported_feature_;  /**< generate() が対応不能な命令を検出した場合の説明 */
  std::ostringstream out_;     /**< 出力ストリーム */

  // フィルタの文字列引数は VM と同様 var_ref.filters に格納され、filter_string
  // オペコードの operand3 には入らない。resolve_filtered で現在の var_ref を記録し、
  // 後続の filter_string が対応エントリから文字列引数を読めるよう位置を追跡する。
  bc::var_ref const* cur_filter_ref_ = nullptr; /**< フィルタチェーン中の現在の var_ref */
  std::size_t filter_str_pos_ = 0;              /**< filter_string の処理位置 */
  bool in_loop_unknown_dispatch_ = false;       /**< 未解決 loop.* の dispatch callback 生成中（制御移動 return を bool 化） */

  /**
   * @brief インデント付きで 1 行出力
   * @param line 出力する行
   */
  void emit(std::string_view line) {
    for (int i = 0; i < indent_; ++i) out_ << "  ";
    out_ << line << '\n';
  }

  /** @brief インデントなしで 1 行出力 */
  void emit_raw(std::string_view line) {
    out_ << line << '\n';
  }

  /**
   * @brief 文字列を C++ の文字列リテラルに変換
   * @details バックスラッシュ、ダブルクォート、改行、タブをエスケープする
   */
  std::string cpp_string(std::string_view s) const {
    std::string result = "\"";
    for (char c : s) {
      switch (c) {
        case '\\': result += "\\\\"; break;
        case '"': result += "\\\""; break;
        case '\n': result += "\\n"; break;
        case '\t': result += "\\t"; break;
        default:
          /** NUL・制御文字は 3 桁固定長の 8 進エスケープで埋め込む
           *  （生バイトの埋め込みは -Werror や出力切断の原因になるため禁止） */
          if (static_cast<unsigned char>(c) < 0x20 || static_cast<unsigned char>(c) == 0x7F) {
            char buf[8];
            std::snprintf(buf, sizeof(buf), "\\%03o", static_cast<unsigned char>(c));
            result += buf;
          } else {
            result += c;
          }
          break;
      }
    }
    result += '"';
    return result;
  }

  /**
   * @brief 現在の生成コンテキストでの「ルート」式を返す
   * @details メイン関数では data、partial 本体では render_partial_impl の root 引数。
   */
  std::string root_expr() const { return in_partial_ ? "root" : "data"; }

  /**
   * @brief 現在の生成コンテキストでの「現在値」式を返す
   * @details ループ内は要素ラムダ引数 _itemN、メイン関数トップレベルでは data、
   *          partial 本体トップレベルでは render_partial_impl の value 引数。
   */
  std::string value_expr() const {
    if (scope_depth_ > 0) return "_item" + std::to_string(scope_depth_);
    return in_partial_ ? "value" : "data";
  }

  /**
   * @brief 参照が現在値を先に探索する必要があるか判定
   * @details partial は呼び出し時の値型がルート型と異なるため常に二段解決する。
   *          通常ループではコンパイル時にルートのみと実証済みの参照だけを直接解決する。
   */
  bool is_value_relative(bc::var_ref const& ref) const {
    if (ref.is_loop_parent || ref.is_explicit_root ||
        injamm::detail::classify_special_var(ref.key) != injamm::detail::special_var_kind::none) {
      return false;
    }
    if (in_partial_) {
      return true;
    }
    return scope_depth_ > 0 && ref.root_fallback != injamm::detail::root_fb_proven;
  }

  enum class loop_parent_meta_kind {
    none,
    index,
    index1,
    size,
    is_first,
    is_last,
    is_even,
    is_odd,
    key,
    unknown,
  };

  static loop_parent_meta_kind classify_loop_parent_meta_key(std::string_view key) {
    if (key == "index") return loop_parent_meta_kind::index;
    if (key == "index1") return loop_parent_meta_kind::index1;
    if (key == "size") return loop_parent_meta_kind::size;
    if (key == "is_first") return loop_parent_meta_kind::is_first;
    if (key == "is_last") return loop_parent_meta_kind::is_last;
    if (key == "is_even") return loop_parent_meta_kind::is_even;
    if (key == "is_odd") return loop_parent_meta_kind::is_odd;
    if (key == "key") return loop_parent_meta_kind::key;
    return loop_parent_meta_kind::none;
  }

  static loop_parent_meta_kind classify_loop_parent_meta(bc::var_ref const& ref) {
    if (ref.is_explicit_root) return loop_parent_meta_kind::none;
    if (!ref.is_loop_parent &&
        !(std::string_view{ref.key}.starts_with("loop.parent.") || ref.key == "loop.parent")) {
      return loop_parent_meta_kind::none;
    }
    if (auto const mapped = classify_loop_parent_meta_key(ref.key);
        mapped != loop_parent_meta_kind::none) {
      return mapped;
    }
    if (std::string_view key = ref.key; key.starts_with("loop.parent.")) {
      auto const mapped = classify_loop_parent_meta_key(key.substr(12));
      if (mapped != loop_parent_meta_kind::none) return mapped;
    }
    /** 素の "loop.parent" は VM では classify_special_var が loop_unknown になり
     *  未解決（無出力/偽）として扱われるため、size へのマップは行わない。 */
    return loop_parent_meta_kind::unknown;
  }

  /** @brief 既知のループメタ（index/size 等）を使う参照か
   *  @details loop_unknown / lp_unknown は VM では通常フィールドとして走査されるため、
   *          ループのインデックス形式（_iN/_sizeN）を必要としない。 */
  static bool uses_known_loop_meta(bc::var_ref const& ref) {
    if (ref.is_size_ref) return false;
    auto const kind = classify_loop_parent_meta(ref);
    if (kind != loop_parent_meta_kind::none && kind != loop_parent_meta_kind::unknown) return true;
    if (ref.is_explicit_root || !std::string_view{ref.key}.starts_with("loop.")) return false;
    switch (injamm::detail::classify_special_var(ref.key)) {
    case injamm::detail::special_var_kind::loop_index:
    case injamm::detail::special_var_kind::loop_index1:
    case injamm::detail::special_var_kind::loop_size:
    case injamm::detail::special_var_kind::loop_is_first:
    case injamm::detail::special_var_kind::loop_is_last:
    case injamm::detail::special_var_kind::loop_is_even:
    case injamm::detail::special_var_kind::loop_is_odd:
      return true;
    default:
      return false;
    }
  }

  /** @brief 型に実在すれば値を参照し、無ければ何もしない未解決 loop.* 参照か */
  static bool is_loop_unknown_ref(bc::var_ref const& ref) {
    if (ref.is_explicit_root) return false;
    auto const special = injamm::detail::classify_special_var(ref.key);
    return special == injamm::detail::special_var_kind::loop_unknown ||
           special == injamm::detail::special_var_kind::lp_unknown;
  }

  /** @brief ループ文脈（index/size）を要求する special 参照か */
  static bool uses_loop_special_context(bc::var_ref const& ref) {
    if (ref.is_explicit_root) return false;
    auto const special = injamm::detail::classify_special_var(ref.key);
    return (special != injamm::detail::special_var_kind::none &&
            special != injamm::detail::special_var_kind::loop_unknown &&
            special != injamm::detail::special_var_kind::lp_unknown) ||
           uses_known_loop_meta(ref);
  }

  std::string resolve_loop_parent_access(bc::var_ref const& ref) const {
    auto const parent_loop = parent_loop_context_expr();
    switch (classify_loop_parent_meta(ref)) {
      case loop_parent_meta_kind::index:
        return "(" + parent_loop + ".active ? " + parent_loop + ".index : 0)";
      case loop_parent_meta_kind::index1:
        return "(" + parent_loop + ".active ? (" + parent_loop + ".index + 1) : 0)";
      case loop_parent_meta_kind::size:
        return "(" + parent_loop + ".active ? " + parent_loop + ".size : 0)";
      case loop_parent_meta_kind::is_first:
        return "(" + parent_loop + ".active && " + parent_loop + ".index == 0)";
      case loop_parent_meta_kind::is_last:
        return "(" + parent_loop + ".active && " + parent_loop + ".index + 1 == " + parent_loop + ".size)";
      case loop_parent_meta_kind::is_even:
        return "(" + parent_loop + ".active && " + parent_loop + ".index % 2 == 0)";
      case loop_parent_meta_kind::is_odd:
        return "(" + parent_loop + ".active && " + parent_loop + ".index % 2 == 1)";
      case loop_parent_meta_kind::key:
      case loop_parent_meta_kind::unknown:
      case loop_parent_meta_kind::none:
        return "std::string_view{}";
    }
    return "std::string_view{}";
  }

  /** @brief 既知 loop.* / loop.parent.* メタ値の参照式 */
  struct loop_meta_ref {
    std::string loop;
    std::string value;
    bool numeric = true;
  };

  /** @brief 既知 loop.* / loop.parent.* メタ値をループ文脈式から解決する（未知・未対応は nullopt） */
  std::optional<loop_meta_ref> resolve_loop_meta_ref(bc::var_ref const& ref) const {
    if (ref.is_explicit_root || ref.is_size_ref) return std::nullopt;
    if (ref.is_loop_parent) {
      auto const kind = classify_loop_parent_meta(ref);
      if (kind == loop_parent_meta_kind::none || kind == loop_parent_meta_kind::unknown) return std::nullopt;
      auto const loop = parent_loop_context_expr();
      switch (kind) {
      case loop_parent_meta_kind::index:    return loop_meta_ref{loop, loop + ".index", true};
      case loop_parent_meta_kind::index1:   return loop_meta_ref{loop, "(" + loop + ".index + 1)", true};
      case loop_parent_meta_kind::size:     return loop_meta_ref{loop, loop + ".size", true};
      case loop_parent_meta_kind::is_first: return loop_meta_ref{loop, "(" + loop + ".index == 0)", false};
      case loop_parent_meta_kind::is_last:  return loop_meta_ref{loop, "(" + loop + ".index + 1 == " + loop + ".size)", false};
      case loop_parent_meta_kind::is_even:  return loop_meta_ref{loop, "(" + loop + ".index % 2 == 0)", false};
      case loop_parent_meta_kind::is_odd:   return loop_meta_ref{loop, "(" + loop + ".index % 2 == 1)", false};
      default: return std::nullopt;
      }
    }
    if (!std::string_view{ref.key}.starts_with("loop.")) return std::nullopt;
    auto const loop = loop_context_expr();
    switch (injamm::detail::classify_special_var(ref.key)) {
    case injamm::detail::special_var_kind::loop_index:    return loop_meta_ref{loop, loop + ".index", true};
    case injamm::detail::special_var_kind::loop_index1:   return loop_meta_ref{loop, "(" + loop + ".index + 1)", true};
    case injamm::detail::special_var_kind::loop_size:     return loop_meta_ref{loop, loop + ".size", true};
    case injamm::detail::special_var_kind::loop_is_first: return loop_meta_ref{loop, "(" + loop + ".index == 0)", false};
    case injamm::detail::special_var_kind::loop_is_last:  return loop_meta_ref{loop, "(" + loop + ".index + 1 == " + loop + ".size)", false};
    case injamm::detail::special_var_kind::loop_is_even:  return loop_meta_ref{loop, "(" + loop + ".index % 2 == 0)", false};
    case injamm::detail::special_var_kind::loop_is_odd:   return loop_meta_ref{loop, "(" + loop + ".index % 2 == 1)", false};
    default: return std::nullopt;
    }
  }

  /** @brief 既知の現在ループ loop.* メタ値を出力する（未対応種別は false） */
  bool emit_loop_meta_value(bc::var_ref const& ref, bool raw) {
    auto const meta = resolve_loop_meta_ref(ref);
    if (!meta) return false;
    auto const prefix = raw ? std::string{"append_value(out, "} : std::string{"html_escape_append_value(out, "};
    emit("if (" + meta->loop + ".active) {");
    ++indent_;
    if (meta->numeric) {
      emit("append_number(out, " + meta->value + ");");
    } else {
      emit(prefix + meta->value + ");");
    }
    --indent_;
    emit("} else {");
    ++indent_;
    emit_loop_unknown_value(ref, raw, false);
    --indent_;
    emit("}");
    return true;
  }

  /** @brief 未解決 loop.* を値側 → ルート側の実在フィールド走査で出力する
   *  @details VM handle_emit_var と同一の value → root 解決順（unknown loop.* は
   *          実在フィールドとしてルート型にも解決される）。
   *          is_loop_parent 既知メタのフォールバックでは VM が root を探索しないため
   *          allow_root=false で値側のみに限定する。 */
  void emit_loop_unknown_value(bc::var_ref const& ref, bool raw, bool allow_root = true) {
    auto const prefix = raw ? std::string{"append_value(out, "} : std::string{"html_escape_append_value(out, "};
    emit(cgns_name() + "::cg_loop_get_" + hex_encode(ref.key) + "(" + value_expr() + ", " +
         (allow_root ? root_expr() : value_expr()) +
         ", [&](const auto& _lv) { " + prefix + "_lv); }, []() {});");
  }

  /** @brief 未解決 loop.* の .size を値側 → ルート側の実在フィールド走査で出力する。
   *  @details VM handle_emit_var_size と同一規則で、実在フィールドが無ければ unknown_key を返す。 */
  void emit_loop_unknown_size(bc::var_ref const& ref, bool allow_root = true) {
    auto const stat = "_lsz_stat" + std::to_string(++lambda_seq_);
    emit("auto " + stat + " = " + cgns_name() + "::cg_loop_get_" + hex_encode(ref.key) + "(" +
         value_expr() + ", " + (allow_root ? root_expr() : value_expr()) +
         ", [&](const auto& _lv) -> std::expected<void, injamm::error_ctx> { append_number(out, value_size(_lv)); return {}; }, "
         "[&]() -> std::expected<void, injamm::error_ctx> { return std::unexpected(injamm::error_ctx{.ec = injamm::error_code::unknown_key}); });");
    emit("if (!" + stat + ") " + error_return_statement(stat));
  }

  /** @brief loop.parent.* / bare loop.* の emit を VM の解決規則で生成する
   *  @details VM handle_emit_var は is_loop_parent 参照を親ループのメタデータとして解決し、
   *          親ループが無ければ値側のフィールド走査へフォールバックする。
   *          既知の loop.* メタ（loop.index 等）もループ文脈から解決し、ループ外時のみ
   *          値側のフィールド走査へフォールバックする（通常 emit は emit_at_* へ脱糖されるため raw のみ到達）。
   *  @return 生成した場合は true（呼び出し側は通常の emit をスキップする）
   */
  bool emit_loop_parent_value(bc::var_ref const& ref, bool raw) {
    if (ref.is_explicit_root) return false;
    if (!ref.is_loop_parent) {
      auto const sp = injamm::detail::classify_special_var(ref.key);
      if (sp == injamm::detail::special_var_kind::this_) {
        auto const fn = raw ? std::string{"append_value(out, "} : std::string{"html_escape_append_value(out, "};
        emit(fn + value_expr() + ");");
        return true;
      }
      if (emit_loop_meta_value(ref, raw)) return true;
      if (sp != injamm::detail::special_var_kind::none) {
        emit_loop_unknown_value(ref, raw);
        return true;
      }
      return false;
    }
    auto const kind = classify_loop_parent_meta(ref);
    if (kind == loop_parent_meta_kind::none) return false;
    if (kind == loop_parent_meta_kind::unknown || kind == loop_parent_meta_kind::key) {
      /** VM は lp_unknown も値側のフィールド走査へフォールバックする。
       *  lp_key は map 反復キーが必要なため find_unsupported が拒否する（到達しない）。 */
      emit_loop_unknown_value(ref, raw);
      return true;
    }
    auto const parent = parent_loop_context_expr();
    auto const prefix = raw ? std::string{"append_value(out, "} : std::string{"html_escape_append_value(out, "};
    bool numeric = true;
    std::string meta;
    switch (kind) {
      case loop_parent_meta_kind::index:    meta = parent + ".index"; break;
      case loop_parent_meta_kind::index1:   meta = "(" + parent + ".index + 1)"; break;
      case loop_parent_meta_kind::size:     meta = parent + ".size"; break;
      case loop_parent_meta_kind::is_first: numeric = false; meta = "(" + parent + ".index == 0)"; break;
      case loop_parent_meta_kind::is_last:  numeric = false; meta = "(" + parent + ".index + 1 == " + parent + ".size)"; break;
      case loop_parent_meta_kind::is_even:  numeric = false; meta = "(" + parent + ".index % 2 == 0)"; break;
      case loop_parent_meta_kind::is_odd:   numeric = false; meta = "(" + parent + ".index % 2 == 1)"; break;
      default: return true;
    }
    /** VM と同じく、親ループが無ければ値側のフィールド走査へフォールバックする */
    emit("if (" + parent + ".active) {");
    ++indent_;
    emit(numeric ? ("append_number(out, " + meta + ");") : (prefix + meta + ");"));
    --indent_;
    emit("} else {");
    ++indent_;
    /** VM は親メタの無効時 fallback で root を探索しない（root_fallback が none のため） */
    emit_loop_unknown_value(ref, raw, false);
    --indent_;
    emit("}");
    return true;
  }

  /** @brief ループ束縛（内包セクションの要素）を解決する。VM try_resolve_loop_binding と同一規則。
   *  @details キーが束縛名と一致／束縛名. で始まるとき、束縛スコープ（_itemN）のサブキー参照へ書き換える。
   *           生成コードは実行時型で分岐できないため、コンテナ判定を含むヘルパ cg_bind_* 経由で出力する
   *           （スカラー/文字列/optional セクションは VM も束縛を作らないため旧来の full-key 二段解決）。
   *           {{#if n == items.n}} 等の変数 RHS で二重除去（旧実装の OOB / 不正な r.items.n）を起こさない。 */
  std::string resolve_binding_access(bc::var_ref const& ref, bool compare_rhs = false) const {
    if (ref.is_explicit_root || ref.is_loop_parent ||
        injamm::detail::classify_special_var(ref.key) != injamm::detail::special_var_kind::none) {
      return {};
    }
    for (auto it = open_blocks_.rbegin(); it != open_blocks_.rend(); ++it) {
      /** {{else}} 本体は外側スコープで生成されるため束縛に一致させない */
      if (it->binding_name.empty() || it->phase != block_phase::main) continue;
      auto const& bn = it->binding_name;
      if (ref.key == bn ||
          (ref.key.size() > bn.size() && ref.key.starts_with(bn) && ref.key[bn.size()] == '.')) {
        /** .size の自己参照（{{#fl}}[{{fl.size}}]）は root 側コンテナサイズを意味するため、
         *  binding_first 未実証なら束縛へ落とさない（VM resolve_size_ref_value と同一規則） */
        if (ref.is_size_ref && ref.key == bn && !ref.binding_first) continue;
        binding_keys_.emplace(bn, ref.key);
        auto const h       = hex_encode(bn + std::string{'\x1f'} + ref.key);
        auto const proven  = ref.root_fallback == injamm::detail::root_fb_proven;
        auto const suffix  = compare_rhs
                                 ? std::string{"_rhs_"}
                                 : (ref.binding_first ? std::string{"_bf_"} : (proven ? std::string{"_p_"} : std::string{"_"}));
        /** cur は現在スコープの値（ローカルパス優先チェック用）、v は束縛セクションの現在要素。
         *  祖先束縛（外側ループ）では現在要素と束縛要素が異なるため両方渡す
         *  （VM canonical 順: binding_first 束縛 → root_fb_proven → cur ローカル → 束縛 → root。
         *  比較 RHS（variable）は cur ローカル → root → 束縛）。 */
        auto const elem_expr = "_item" + std::to_string(it->idx);
        return cgns_name() + "::cg_bind" + suffix + h + "(" +
               it->access + ", " + value_expr() + ", " + elem_expr + ", " + root_expr() + ")";
      }
    }
    return {};
  }

  /** @brief ドット区切りパスをセグメント列へ分割する */
  static std::vector<std::string> split_field_segments(std::string_view path) {
    std::vector<std::string> segs;
    std::size_t pos = 0;
    while (pos <= path.size()) {
      auto const dot = path.find('.', pos);
      auto const end = (dot == std::string_view::npos) ? path.size() : dot;
      if (end > pos) {
        segs.emplace_back(path.substr(pos, end - pos));
      }
      if (dot == std::string_view::npos) break;
      pos = dot + 1;
    }
    return segs;
  }

  /** @brief フィールドパスとその全セグメントをヘルパ生成対象へ登録する */
  void register_field_path(std::string_view path) const {
    if (path.empty() || path == "this" || path[0] == '@') return;
    if (!injamm::detail::is_valid_cpp_dotted_path(path, /*allow_this=*/false)) return;
    field_paths_.emplace(path);
    for (auto const& seg : split_field_segments(path)) {
      field_segments_.insert(seg);
    }
  }

  /** @brief Glaze メンバ名オーバーライド対応済みのフィールドパス参照式を返す */
  std::string field_path_expr(std::string const& base_expr, std::string const& path) const {
    register_field_path(path);
    return cgns_name() + "::cg_path_" + hex_encode(path) + "(" + base_expr + ")";
  }

  /**
   * @brief 変数参照を C++ のフィールドアクセス式に変換
   * @details Glaze の glz::meta メンバ名オーバーライド（glz::object("alias", &T::internal)）と
   *          通常の直接フィールドアクセスの両方をコンパイル時ゼロコストで解決する cg_path_* を返す。
   */
  std::string resolve_access(bc::var_ref const& ref) const {
    if (ref.is_loop_parent) {
      return resolve_loop_parent_access(ref);
    }

    /** ルート型フォールバック参照: ルートデータのフィールドを直接アクセスする。
     *  明示 root.X は partial 内でも値側へフォールバックしない */
    if ((ref.root_fallback == injamm::detail::root_fb_proven && !in_partial_) || ref.is_explicit_root) {
      return field_path_expr(root_expr(), ref.key);
    }

    if (is_value_relative(ref)) {
      return field_path_expr(value_expr(), ref.key);
    }

    if (ref.has_dot) {
      return field_path_expr(root_expr(), ref.key);
    }

    if (in_partial_) {
      return field_path_expr("value", ref.key);
    }

    return field_path_expr(root_expr(), ref.key);
  }

  /**
   * @brief 二段解決ヘルパの呼び出し式を返す
   * @details 値側にキーが無い場合にルートへフォールバックするヘルパ関数テンプレート
   *          （emit_header でキーごとに生成）を呼び出す式を組み立てる。
   *          ジェネリックラムダ内に `if constexpr (requires { _item1.key; })`
   *          を直接出力すると、Clang / MSVC がラムダ式の実体化時に破棄側
   *          （data.key）を検証してしまい、ルート型にキーが無いとコンパイル
   *          エラーになる。関数テンプレート内の if constexpr は破棄側が
   *          遅延実体化されるため、ヘルパ経由なら全コンパイラで動作する。
   */
  std::string two_stage_access(std::string const& key) const {
    return cgns_name() + "::cg_get_" + hex_encode(key) + "(" + value_expr() + ", " + root_expr() + ")";
  }

  /** @brief 二段解決ヘルパを格納する名前空間名（関数名プレフィックス由来でヘッダごとに一意） */
  std::string cgns_name() const { return "cgns_" + (func_prefix_.empty() ? std::string("render") : func_prefix_); }

  /** @brief 任意のバイト列を大文字16進表現へ一意に変換 */
  static std::string hex_encode(std::string const& value) {
    std::string s;
    s.reserve(value.size() * 2);
    constexpr std::string_view digits = "0123456789ABCDEF";
    for (auto const c : value) {
      auto const uc = static_cast<unsigned char>(c);
      s += digits[uc >> 4];
      s += digits[uc & 0x0F];
    }
    return s;
  }

  /** @brief 生成ヘッダ固有のプリプロセッサガード名 */
  std::string header_guard_name() const {
    auto const prefix = func_prefix_.empty() ? std::string{"render"} : func_prefix_;
    return "INJAMM_CODEGEN_NS_" + hex_encode(namespace_) + "_FN_" + hex_encode(prefix) + "_HPP";
  }

  /** @brief 同一生成名前空間で public partial fallback を一度だけ定義するガード名 */
  std::string partial_fallback_guard_name() const {
    return "INJAMM_CODEGEN_PARTIAL_FALLBACK_NS_" + hex_encode(namespace_) + "_HPP";
  }

  /** @brief partial 内部ディスパッチの生成ヘッダ固有名 */
  std::string partial_impl_name() const {
    auto const prefix = func_prefix_.empty() ? std::string{"render"} : func_prefix_;
    return prefix + "_partial_impl";
  }

  /** @brief public partial overload を識別する制約用タグ名 */
  std::string partial_tag_name() const {
    auto const prefix = func_prefix_.empty() ? std::string{"render"} : func_prefix_;
    return prefix + "_partial_tag";
  }

  /** @brief partial を prefix 単位で明示選択できる public API 名 */
  std::string prefixed_partial_api_name() const {
    auto const prefix = func_prefix_.empty() ? std::string{"render"} : func_prefix_;
    return prefix == "render" ? std::string{"render_partial"} : prefix + "_partial";
  }

  /** @brief 現在値 → 束縛 → ルートの優先順位を含むアクセス式を返す */
  std::string resolve_value_access(bc::var_ref const& ref) const {
    /** 明示 root.X はルートのみ（束縛に一致させない）。
     *  .size の自己参照は resolve_binding_access 内でスキップされる。 */
    if (!ref.is_explicit_root) {
      if (auto acc = resolve_binding_access(ref); !acc.empty()) {
        return acc;
      }
    }
    return is_value_relative(ref) ? two_stage_access(ref.key) : resolve_access(ref);
  }

  /** @brief 比較 RHS（variable / field）のアクセス式を VM handle_emit_if_cmp の解決順で返す
   *  @details 明示 root.X はルートのみ。field は現在値 → ルート。
   *           variable は現在値 → ルート → 外側ループ束縛（cg_bind_rhs_*）。 */
  std::string resolve_compare_rhs_access(bc::var_ref const& ref, injamm::detail::compare_operand_kind kind) const {
    if (!ref.is_explicit_root && kind == injamm::detail::compare_operand_kind::variable) {
      if (auto acc = resolve_binding_access(ref, /*compare_rhs=*/true); !acc.empty()) {
        return acc;
      }
    }
    return is_value_relative(ref) ? two_stage_access(ref.key) : resolve_access(ref);
  }

  /**
   * @brief 値参照を使った文を出力する
   * @details 値スコープ相対参照（ループ内の _itemN.key / partial 本体トップレベルの
   *          value.key）では、キーが値側に無ければルートへフォールバックする二段解決
   *          ヘルパ（two_stage_access）経由で出力する
   *          （VM handle_call_partial の value → root と同一）。
   * @param prefix 文の前半（アクセス式の直前まで）
   * @param suffix 文の後半（アクセス式の直後から）
   * @param ref 対象の変数参照
   */
  void emit_value_ref(std::string const& prefix, std::string const& suffix, bc::var_ref const& ref) {
    auto acc = resolve_value_access(ref);
    emit(prefix + acc + suffix);
  }

  /**
   * @brief if 条件式を C++ の真偽式に変換
   * @details loop.is_last/loop.is_first は現在のループのインデックス比較に変換する。
   *          （{{#if loop.is_last}} 等。emit_at_section 相当の最適化を if 構文にも適用）
   */
  std::string resolve_if_access(bc::var_ref const& ref) {
    /** .size 参照（{{#if items.size}}）: base のサイズが非ゼロなら真（VM eval_var_truthy と同一） */
    if (ref.is_size_ref) {
      if (!ref.is_explicit_root &&
          (ref.is_loop_parent || injamm::detail::classify_special_var(ref.key) != injamm::detail::special_var_kind::none)) {
        return "(" + cgns_name() + "::cg_loop_opt_size_" + hex_encode(ref.key) + "(" + value_expr() + ", " + root_expr() + ").value_or(0) != 0)";
      }
      return "(value_size(" + resolve_value_access(ref) + ") != 0)";
    }
    if (ref.is_explicit_root) {
      return resolve_value_access(ref);
    }
    auto const parent_loop = parent_loop_context_expr();
    switch (classify_loop_parent_meta(ref)) {
      case loop_parent_meta_kind::index:
        return "(" + parent_loop + ".active && " + parent_loop + ".index != 0)";
      case loop_parent_meta_kind::index1:
        return parent_loop + ".active";
      case loop_parent_meta_kind::size:
        return "(" + parent_loop + ".active && " + parent_loop + ".size != 0)";
      case loop_parent_meta_kind::is_first:
        return "(" + parent_loop + ".active && " + parent_loop + ".index == 0)";
      case loop_parent_meta_kind::is_last:
        return "(" + parent_loop + ".active && " + parent_loop + ".index + 1 == " + parent_loop + ".size)";
      case loop_parent_meta_kind::is_even:
        return "(" + parent_loop + ".active && " + parent_loop + ".index % 2 == 0)";
      case loop_parent_meta_kind::is_odd:
        return "(" + parent_loop + ".active && " + parent_loop + ".index % 2 == 1)";
      case loop_parent_meta_kind::key:
      case loop_parent_meta_kind::unknown:
        /** 未知の loop.parent.* メンバー: VM と同じく値側の実在フィールド走査で真偽評価 */
        return cgns_name() + "::cg_loop_truthy_" + hex_encode(ref.key) + "(" + value_expr() + ", " + root_expr() + ")";
      case loop_parent_meta_kind::none:
        break;
    }
    auto const loop = loop_context_expr();
    switch (injamm::detail::classify_special_var(ref.key)) {
      case injamm::detail::special_var_kind::loop_index:
        return "(" + loop + ".active && " + loop + ".index != 0)";
      case injamm::detail::special_var_kind::loop_index1:
        return loop + ".active";
      case injamm::detail::special_var_kind::loop_size:
        return "(" + loop + ".active && " + loop + ".size != 0)";
      case injamm::detail::special_var_kind::loop_is_first:
        return "(" + loop + ".active && " + loop + ".index == 0)";
      case injamm::detail::special_var_kind::loop_is_last:
        return "(" + loop + ".active && " + loop + ".index + 1 == " + loop + ".size)";
      case injamm::detail::special_var_kind::loop_is_even:
        return "(" + loop + ".active && " + loop + ".index % 2 == 0)";
      case injamm::detail::special_var_kind::loop_is_odd:
        return "(" + loop + ".active && " + loop + ".index % 2 == 1)";
      case injamm::detail::special_var_kind::loop_unknown:
        /** 未知の loop.* メンバー: VM と同じく値側の実在フィールド走査で真偽評価 */
        return cgns_name() + "::cg_loop_truthy_" + hex_encode(ref.key) + "(" + value_expr() + ", " + root_expr() + ")";
      case injamm::detail::special_var_kind::none:
        break;
      default:
        return "false";
    }
    return resolve_value_access(ref);
  }

  /** @brief 親 VM ループ情報を参照する生成式
   *  @details scalar/optional セクションは VM でループ状態を作らないため、その親は
   *          外側ループの親になる。各セクションの dispatch が種別に応じた親を渡す。 */
  std::string parent_loop_context_expr() const {
    for (auto it = open_blocks_.rbegin(); it != open_blocks_.rend(); ++it) {
      if (!it->parent_expr.empty() && it->phase == block_phase::main) return it->parent_expr;
    }
    return in_partial_ ? "_loop_parent" : "codegen_loop_context{}";
  }

  /** @brief 比較で loop.* がループ active 条件を要求するか */
  static bool loop_special_requires_active(injamm::detail::special_var_kind special) {
    return special == injamm::detail::special_var_kind::loop_index ||
           special == injamm::detail::special_var_kind::loop_index1 ||
           special == injamm::detail::special_var_kind::loop_size ||
           special == injamm::detail::special_var_kind::loop_is_first ||
           special == injamm::detail::special_var_kind::loop_is_last ||
           special == injamm::detail::special_var_kind::loop_is_even ||
           special == injamm::detail::special_var_kind::loop_is_odd;
  }

  /** @brief 比較命令の LHS が現在の VM ループ情報を使うか（ガード式が必要か）
   *  @details loop.parent.* は親ループの active、loop.* と this は
   *          現在ループの active をガードに要求する（VM の ok 判定と同一）。 */
  std::string comparison_guard(bc::var_ref const& ref) const {
    if (ref.is_explicit_root || ref.is_size_ref) {
      return {};
    }
    if (ref.is_loop_parent) {
      auto const kind = classify_loop_parent_meta(ref);
      if (kind == loop_parent_meta_kind::index || kind == loop_parent_meta_kind::index1 ||
          kind == loop_parent_meta_kind::size || kind == loop_parent_meta_kind::is_first ||
          kind == loop_parent_meta_kind::is_last || kind == loop_parent_meta_kind::is_even ||
          kind == loop_parent_meta_kind::is_odd) {
        return parent_loop_context_expr() + ".active && ";
      }
      return {};
    }
    auto const special = injamm::detail::classify_special_var(ref.key);
    if (special == injamm::detail::special_var_kind::this_ || loop_special_requires_active(special)) {
      return loop_context_expr() + ".active && ";
    }
    return {};
  }

  /** @brief 比較命令がループ文脈（active ガード）を要求するか（LHS / RHS の両方を含む） */
  bool comparison_needs_loop_context(bc::var_ref const& ref) const {
    return !comparison_guard_full(ref).empty();
  }

  /** @brief 比較のループ文脈依存（LHS / RHS の両方）を判定する
   *  @details LHS と RHS の双方がループ文脈に依存する場合（例: loop.index == loop.parent.index）は
   *  両方の active ガードを結合する。inactive 時に既定値 0 と誤比較されることを防ぐ。 */
  std::string comparison_guard_full(bc::var_ref const& ref) const {
    auto        lhs_guard = comparison_guard(ref);
    std::string rhs_guard;
    auto const  rhs_kind = static_cast<injamm::detail::compare_operand_kind>(ref.compare_rhs_kind);
    if (rhs_kind == injamm::detail::compare_operand_kind::this_ ||
        rhs_kind == injamm::detail::compare_operand_kind::loop_special) {
      rhs_guard = loop_context_expr() + ".active && ";
    } else if (rhs_kind == injamm::detail::compare_operand_kind::parent_loop_special) {
      rhs_guard = parent_loop_context_expr() + ".active && ";
    }
    if (lhs_guard.empty()) return rhs_guard;
    if (rhs_guard.empty() || rhs_guard == lhs_guard) return lhs_guard;
    return lhs_guard + rhs_guard;
  }

  /** @brief 比較命令の左辺を C++ 式へ変換する */
  std::string resolve_compare_lhs(bc::var_ref const& ref) const {
    /** .size 左辺（{{#if items.size == 2}}）: サイズ値との数値比較（VM handle_emit_if_cmp と同一） */
    if (ref.is_size_ref) {
      if (!ref.is_explicit_root &&
          (ref.is_loop_parent || injamm::detail::classify_special_var(ref.key) != injamm::detail::special_var_kind::none)) {
        return cgns_name() + "::cg_loop_opt_size_" + hex_encode(ref.key) + "(" + value_expr() + ", " + root_expr() + ")";
      }
      return "static_cast<long long>(value_size(" + resolve_value_access(ref) + "))";
    }
    if (ref.is_explicit_root) {
      return resolve_value_access(ref);
    }
    if (ref.is_loop_parent) {
      /** loop.parent.* メタ値: 親ループのコンテキスト式へ数値化（真偽系は 0/1） */
      auto const kind        = classify_loop_parent_meta(ref);
      auto const parent_loop = parent_loop_context_expr();
      switch (kind) {
        case loop_parent_meta_kind::index:    return parent_loop + ".index";
        case loop_parent_meta_kind::index1:   return parent_loop + ".index + 1";
        case loop_parent_meta_kind::size:     return parent_loop + ".size";
        case loop_parent_meta_kind::is_first: return "(" + parent_loop + ".index == 0)";
        case loop_parent_meta_kind::is_last:  return "(" + parent_loop + ".index + 1 == " + parent_loop + ".size)";
        case loop_parent_meta_kind::is_even:  return "(" + parent_loop + ".index % 2 == 0)";
        case loop_parent_meta_kind::is_odd:   return "(" + parent_loop + ".index % 2 == 1)";
        default:
          return cgns_name() + "::cg_loop_val_" + hex_encode(ref.key) + "(" + value_expr() + ", " + root_expr() + ")";
      }
    }
    auto const special = injamm::detail::classify_special_var(ref.key);
    auto const loop = loop_context_expr();
    switch (special) {
      case injamm::detail::special_var_kind::none:
        return resolve_value_access(ref);
      case injamm::detail::special_var_kind::this_:
        return value_expr();
      case injamm::detail::special_var_kind::loop_index:
        return loop + ".index";
      case injamm::detail::special_var_kind::loop_index1:
        return loop + ".index + 1";
      case injamm::detail::special_var_kind::loop_size:
        return loop + ".size";
      case injamm::detail::special_var_kind::loop_is_first:
        return "(" + loop + ".index == 0)";
      case injamm::detail::special_var_kind::loop_is_last:
        return "(" + loop + ".index + 1 == " + loop + ".size)";
      case injamm::detail::special_var_kind::loop_is_even:
        return "(" + loop + ".index % 2 == 0)";
      case injamm::detail::special_var_kind::loop_is_odd:
        return "(" + loop + ".index % 2 == 1)";
      default:
        return cgns_name() + "::cg_loop_val_" + hex_encode(ref.key) + "(" + value_expr() + ", " + root_expr() + ")";
    }
  }

  /** @brief 比較 RHS の変数参照を通常の value → root 解決規則へ写す */
  static bc::var_ref make_compare_rhs_ref(bc::var_ref const& ref) {
    bc::var_ref rhs_ref;
    std::string_view key = ref.compare_rhs_text;
    /** root.X はルート値の X（値側走査を skip）。コンパイラは root. を除去して
     *  compare_rhs_root に記録するため、フラグを主に参照する。 */
    if (ref.compare_rhs_root) {
      rhs_ref.root_fallback = injamm::detail::root_fb_proven;
      rhs_ref.is_explicit_root = true;
    } else if (key.starts_with("root.") && key.size() > 5) {
      key = key.substr(5);
      rhs_ref.root_fallback = injamm::detail::root_fb_proven;
      rhs_ref.is_explicit_root = true;
    } else {
      rhs_ref.root_fallback = injamm::detail::root_fb_unproven;
    }
    rhs_ref.key.assign(key.data(), key.size());
    rhs_ref.has_dot = key.find('.') != std::string_view::npos;
    rhs_ref.is_loop_parent = !rhs_ref.is_explicit_root && key.starts_with("loop.parent.");
    return rhs_ref;
  }

  /** @brief compare_rhs_kind に応じた比較 RHS の C++ 式を返す */
  std::string get_compare_rhs_expression(bc::var_ref const& ref) const {
    auto const kind = static_cast<injamm::detail::compare_operand_kind>(ref.compare_rhs_kind);
    switch (kind) {
      case injamm::detail::compare_operand_kind::int_literal: {
        return std::to_string(ref.int_filters[0].arg);
      }
      case injamm::detail::compare_operand_kind::int64_literal: {
        /** LLONG_MIN は -9223372036854775808LL が符号なしリテラルになるため分割して埋め込む */
        if (ref.compare_rhs_text == "-9223372036854775808") {
          return "std::int64_t{-9223372036854775807LL - 1}";
        }
        return "std::int64_t{" + ref.compare_rhs_text + "LL}";
      }
      case injamm::detail::compare_operand_kind::uint64_literal: {
        return "std::uint64_t{" + ref.compare_rhs_text + "ull}";
      }
      case injamm::detail::compare_operand_kind::float_literal: {
        /** 値をビット列で正確に埋め込む（十進リテラル化の丸め問題を回避） */
        char buf[32];
        std::snprintf(buf, sizeof(buf), "0x%016llx",
                      static_cast<unsigned long long>(std::bit_cast<std::uint64_t>(ref.compare_rhs_float)));
        return std::string("injamm::detail::double_from_bits(std::uint64_t{") + buf + "ull})";
      }
      case injamm::detail::compare_operand_kind::string_literal: {
        return "std::string_view{" + cpp_string(ref.compare_rhs_text) + ", " +
               std::to_string(ref.compare_rhs_text.size()) + "u}";
      }
      case injamm::detail::compare_operand_kind::variable:
      case injamm::detail::compare_operand_kind::field:
      case injamm::detail::compare_operand_kind::this_:
      case injamm::detail::compare_operand_kind::loop_special:
      case injamm::detail::compare_operand_kind::parent_loop_special: {
        auto const rhs_text = std::string_view{ref.compare_rhs_text};
        /** .size 右辺（{{#if id == children.size}}）: base のサイズ値との比較
         *  （VM handle_emit_if_cmp の .size 右辺と同一規則。素のメンバーアクセスを
         *  生成すると ill-formed になるため value_size へ正規化する） */
        if ((kind == injamm::detail::compare_operand_kind::variable ||
             kind == injamm::detail::compare_operand_kind::field) &&
            rhs_text.size() > 5 && rhs_text.ends_with(".size") &&
            (ref.compare_rhs_root ||
             injamm::detail::classify_special_var(rhs_text) == injamm::detail::special_var_kind::none)) {
          auto base_ref       = make_compare_rhs_ref(ref);
          std::string_view base_key = rhs_text.substr(0, rhs_text.size() - 5);
          /** root.X.size はルート値の X サイズ */
          if (ref.compare_rhs_root) {
            base_ref.root_fallback = injamm::detail::root_fb_proven;
            base_ref.is_explicit_root = true;
          } else if (base_key.starts_with("root.") && base_key.size() > 5) {
            base_key = base_key.substr(5);
            base_ref.root_fallback = injamm::detail::root_fb_proven;
            base_ref.is_explicit_root = true;
          }
          base_ref.key            = std::string{base_key};
          base_ref.has_dot        = base_ref.key.find('.') != std::string::npos;
          base_ref.is_loop_parent = !base_ref.is_explicit_root && std::string_view{base_ref.key}.starts_with("loop.parent.");
          base_ref.is_size_ref    = true;
          return "static_cast<long long>(value_size(" + resolve_compare_rhs_access(base_ref, kind) + "))";
        }
        auto const rhs_ref = make_compare_rhs_ref(ref);
        if (!rhs_ref.is_explicit_root) {
          auto const special = injamm::detail::classify_special_var(rhs_ref.key);
          if (special != injamm::detail::special_var_kind::none) {
            /** 変数右辺が loop.* / loop.parent.* / this メタ参照: ループ状態から数値化する
             *  （VM handle_emit_if_cmp の変数右辺メタ解決と同一規則） */
            if (rhs_ref.is_loop_parent) {
              auto const lp_kind     = classify_loop_parent_meta(rhs_ref);
              auto const parent_loop = parent_loop_context_expr();
              switch (lp_kind) {
                case loop_parent_meta_kind::index:    return parent_loop + ".index";
                case loop_parent_meta_kind::index1:   return parent_loop + ".index + 1";
                case loop_parent_meta_kind::size:     return parent_loop + ".size";
                case loop_parent_meta_kind::is_first: return "(" + parent_loop + ".index == 0)";
                case loop_parent_meta_kind::is_last:  return "(" + parent_loop + ".index + 1 == " + parent_loop + ".size)";
                case loop_parent_meta_kind::is_even:  return "(" + parent_loop + ".index % 2 == 0)";
                case loop_parent_meta_kind::is_odd:   return "(" + parent_loop + ".index % 2 == 1)";
                default:
                  return cgns_name() + "::cg_loop_val_" + hex_encode(rhs_ref.key) + "(" + value_expr() + ", " + root_expr() + ")";
              }
            }
            auto const loop = loop_context_expr();
            switch (special) {
              case injamm::detail::special_var_kind::this_:
                return value_expr();
              case injamm::detail::special_var_kind::loop_index:
                return loop + ".index";
              case injamm::detail::special_var_kind::loop_index1:
                return "(" + loop + ".index + 1)";
              case injamm::detail::special_var_kind::loop_size:
                return loop + ".size";
              case injamm::detail::special_var_kind::loop_is_first:
                return "(" + loop + ".index == 0)";
              case injamm::detail::special_var_kind::loop_is_last:
                return "(" + loop + ".index + 1 == " + loop + ".size)";
              case injamm::detail::special_var_kind::loop_is_even:
                return "(" + loop + ".index % 2 == 0)";
              case injamm::detail::special_var_kind::loop_is_odd:
                return "(" + loop + ".index % 2 == 1)";
              default:
                return cgns_name() + "::cg_loop_val_" + hex_encode(rhs_ref.key) + "(" + value_expr() + ", " + root_expr() + ")";
            }
          }
        }
        return resolve_compare_rhs_access(rhs_ref, kind);
      }
      case injamm::detail::compare_operand_kind::none: {
        // is_valid_compare_ref が none を拒否するため通常到達しない（防御的に 0）
        return ref.int_filters.empty() ? "0" : std::to_string(ref.int_filters[0].arg);
      }
      default: {
        return "std::optional<int>{}";
      }
    }
  }

  /** @brief 比較オペコードを生成ヘッダ側の enum 式へ変換する */
  static std::string compare_opcode_expression(bc::opcode op) {
    switch (op) {
      case bc::opcode::emit_if_eq: {
        return "bc_opcode::emit_if_eq";
      }
      case bc::opcode::emit_if_ne: {
        return "bc_opcode::emit_if_ne";
      }
      case bc::opcode::emit_if_gt: {
        return "bc_opcode::emit_if_gt";
      }
      case bc::opcode::emit_if_gte: {
        return "bc_opcode::emit_if_gte";
      }
      case bc::opcode::emit_if_lt: {
        return "bc_opcode::emit_if_lt";
      }
      case bc::opcode::emit_if_lte: {
        return "bc_opcode::emit_if_lte";
      }
      default: {
        return "bc_opcode::emit_if_eq";
      }
    }
  }

  /** @brief 比較 RHS 種別を生成ヘッダ側の enum 式へ変換する */
  static std::string compare_rhs_kind_expression(bc::var_ref const& ref) {
    auto const kind = static_cast<injamm::detail::compare_operand_kind>(ref.compare_rhs_kind);
    switch (kind) {
      case injamm::detail::compare_operand_kind::int_literal: {
        return "compare_operand_kind::int_literal";
      }
      case injamm::detail::compare_operand_kind::string_literal: {
        return "compare_operand_kind::string_literal";
      }
      case injamm::detail::compare_operand_kind::variable: {
        return "compare_operand_kind::variable";
      }
      case injamm::detail::compare_operand_kind::float_literal: {
        return "compare_operand_kind::float_literal";
      }
      case injamm::detail::compare_operand_kind::field: {
        return "compare_operand_kind::field";
      }
      case injamm::detail::compare_operand_kind::this_: {
        return "compare_operand_kind::this_";
      }
      case injamm::detail::compare_operand_kind::loop_special: {
        return "compare_operand_kind::loop_special";
      }
      case injamm::detail::compare_operand_kind::parent_loop_special: {
        return "compare_operand_kind::parent_loop_special";
      }
      case injamm::detail::compare_operand_kind::int64_literal: {
        return "compare_operand_kind::int64_literal";
      }
      case injamm::detail::compare_operand_kind::uint64_literal: {
        return "compare_operand_kind::uint64_literal";
      }
      case injamm::detail::compare_operand_kind::none: {
        return "compare_operand_kind::none";
      }
      default: {
        return "compare_operand_kind::none";
      }
    }
  }

  /** @brief ヘッダファイルの先頭（インクルードガード + include）を生成 */
  void emit_header() {
    auto const guard = header_guard_name();
    emit_raw("#pragma once");
    emit_raw("#ifndef " + guard);
    emit_raw("#define " + guard);
    emit_raw("/**");
    emit_raw(" * @file render.hpp");
    emit_raw(" * @brief injamm_codegen によって自動生成されたレンダリング関数");
    emit_raw(" */");
    emit_raw("");
    emit_raw("#include <expected>");
    emit_raw("#include <iterator>");
    emit_raw("#include <string>");
    emit_raw("#include <type_traits>");
    emit_raw("#include <vector>");
    emit_raw("");
    emit_raw("#include <injamm/types.hpp>");
    emit_raw("#if !defined(INJAMM_CODEGEN_NO_GLAZE) && __has_include(<glaze/glaze.hpp>)");
    emit_raw("#include <glaze/glaze.hpp>");
    emit_raw("#ifndef INJAMM_CODEGEN_HAS_GLAZE");
    emit_raw("#define INJAMM_CODEGEN_HAS_GLAZE 1");
    emit_raw("#endif");
    emit_raw("#else");
    emit_raw("#ifndef INJAMM_CODEGEN_HAS_GLAZE");
    emit_raw("#define INJAMM_CODEGEN_HAS_GLAZE 0");
    emit_raw("#endif");
    emit_raw("#endif");
    if (no_simd_) {
      emit_raw("#define INJAMM_CODEGEN_DISABLE_SIMD 1");
    } else {
      emit_raw("#include <injamm/escape.hpp>");
    }
    emit_raw("#include <injamm/codegen_helpers.hpp>");
    emit_raw("");
    emit_raw("namespace " + namespace_ + " {");
    emit_helpers();
    emit_raw("");
  }
  /**
   * @brief 二段解決ヘルパ（キーごとの関数テンプレート）を生成
   * @details 値側にキーが無い場合にルートへフォールバックする。関数テンプレート内の
   *          if constexpr は破棄側が遅延実体化されるため、ジェネリックラムダ内に
   *          requires ガードを直接出力した場合と異なり Clang / MSVC でも動作する。
   *          関数名プレフィックス由来の名前空間に格納し、同一名前空間に複数の
   *          生成ヘッダをインクルードしても衝突しない。
   */
  void emit_helpers() {
    emit_raw("");
    emit_raw("namespace " + cgns_name() + " {");
    emit_raw("struct control_slot {");
    emit_raw("  bool break_requested = false;");
    emit_raw("  bool continue_requested = false;");
    emit_raw("  bool failed = false;             /**< 本体内でエラーが発生した（ルートまで伝播する） */");
    emit_raw("  injamm::error_ctx error{};       /**< 伝播するエラー */");
    emit_raw("};");
    emit_raw("/**");
    emit_raw(" * @brief コンテナ要素を VM セクションの現在値へ変換する");
    emit_raw(" * @details VM は map 系コンテナのセクションで mapped value を現在値とするため、");
    emit_raw(" *          map 由来（key_type/mapped_type 持ち）のコンテナだけ second を参照する。");
    emit_raw(" *          vector<pair<...>> の要素は pair のまま渡す（VM も走査しない）。");
    emit_raw(" */");
    emit_raw("template <class C, class It>");
    emit_raw("inline decltype(auto) cg_elem_of(C const&, It const& it) {");
    emit_raw("  if constexpr (requires { typename C::key_type; typename C::mapped_type; }) {");
    emit_raw("    return (it->second);");
    emit_raw("  } else {");
    emit_raw("    return (*it);");
    emit_raw("  }");
    emit_raw("}");
    emit_raw("/**");
    emit_raw(" * @brief コンテナの要素数を取得する");
    emit_raw(" * @details size() を持たないコンテナ（std::forward_list 等）は");
    emit_raw(" *          begin()/end() で事前走査して数える。");
    emit_raw(" */");
    emit_raw("template <class C>");
    emit_raw("inline std::size_t cg_container_size(C const& c) {");
    emit_raw("  if constexpr (requires { c.size(); }) {");
    emit_raw("    return c.size();");
    emit_raw("  } else {");
    emit_raw("    std::size_t n = 0;");
    emit_raw("    for (auto it = c.begin(); it != c.end(); ++it) ++n;");
    emit_raw("    return n;");
    emit_raw("  }");
    emit_raw("}");
    emit_raw("/**");
    emit_raw(" * @brief VM eval_var_truthy と同一規則の汎用真偽評価");
    emit_raw(" * @details bool/optional/文字列/コンテナ/enum/算術型のみ真偽を評価し、");
    emit_raw(" *          それ以外（reflectable struct・unique_ptr・その他）は false。");
    emit_raw(" */");
    emit_raw("template <class T>");
    emit_raw("inline bool cg_truthy(T const& v) {");
    emit_raw("  using U = std::remove_cvref_t<T>;");
    emit_raw("  if constexpr (codegen_unsupported_string_v<U>) {");
    emit_raw("    static_assert(!codegen_unsupported_string_v<U>,");
    emit_raw("                  \"raw char arrays and volatile C strings are not supported in codegen truthy\");");
    emit_raw("  } else if constexpr (std::same_as<U, bool>) {");
    emit_raw("    return v;");
    emit_raw("  } else if constexpr (injamm::detail::is_std_optional_v<U>) {");
    emit_raw("    return v.has_value();");
    emit_raw("  } else if constexpr (std::same_as<U, std::string> || std::same_as<U, std::string_view> ||");
    emit_raw("                         codegen_c_string_pointer_v<U>) {");
    emit_raw("    return !injamm::detail::to_sv(v).empty();");
    emit_raw("  } else if constexpr (codegen_vector_like<U> || codegen_map_like<U> || codegen_set_like<U>) {");
    emit_raw("    return !v.empty();");
    emit_raw("  } else if constexpr (std::is_arithmetic_v<U>) {");
    emit_raw("    return v != 0;");
    emit_raw("  } else if constexpr (std::is_enum_v<U>) {");
    emit_raw("    return static_cast<std::underlying_type_t<U>>(v) != 0;");
    emit_raw("  } else {");
    emit_raw("    return false;");
    emit_raw("  }");
    emit_raw("}");
    emit_raw("} // namespace " + cgns_name());
    /** 束縛ヘルパのフォールバックが cg_get_* を参照するため、先に二段解決キー・フィールドパスへ足す */
    for (auto const& [bn, full] : binding_keys_) {
      two_stage_keys_.insert(full);
      register_field_path(full);
      if (bn != full) {
        register_field_path(std::string_view{full}.substr(bn.size() + 1));
      }
    }
    for (auto const& key : two_stage_keys_) register_field_path(key);
    for (auto const& key : loop_unknown_keys_) register_field_path(key);
    if (field_paths_.empty() && two_stage_keys_.empty() && loop_unknown_keys_.empty() && binding_keys_.empty()) return;
    emit_raw("");
    emit_raw("namespace " + cgns_name() + " {");
    for (auto const& seg : field_segments_) {
      auto const sh = hex_encode(seg);
      auto const lit = cpp_string(seg);
      emit_raw("template <class T>");
      emit_raw("inline constexpr bool cg_has_seg_" + sh + " =");
      emit_raw("    codegen_field_detail::has_explicit_glaze_meta_v<T>");
      emit_raw("        ? (codegen_field_detail::reflect_key_index_v<T, " + lit + "> >= 0)");
      emit_raw("        : (requires(T const& o) { o." + seg + "; } || (codegen_field_detail::reflect_key_index_v<T, " + lit + "> >= 0));");
      emit_raw("template <class T>");
      emit_raw("inline decltype(auto) cg_seg_" + sh + "(T const& o) {");
      emit_raw("  if constexpr (codegen_field_detail::has_explicit_glaze_meta_v<T>) {");
      emit_raw("    return codegen_field_detail::reflect_get<" + lit + ">(o);");
      emit_raw("  } else if constexpr (requires { o." + seg + "; }) {");
      emit_raw("    return (o." + seg + ");");
      emit_raw("  } else {");
      emit_raw("    return codegen_field_detail::reflect_get<" + lit + ">(o);");
      emit_raw("  }");
      emit_raw("}");
    }
    for (auto const& path : field_paths_) {
      auto const ph   = hex_encode(path);
      auto const segs = split_field_segments(path);
      emit_raw("template <class T>");
      emit_raw("consteval bool cg_has_path_" + ph + "() noexcept {");
      if (segs.size() == 1) {
        emit_raw("  return cg_has_seg_" + hex_encode(segs[0]) + "<T>;");
      } else {
        std::string ind = "  ";
        for (std::size_t si = 0; si < segs.size(); ++si) {
          auto const tname = (si == 0) ? std::string{"T"} : ("T" + std::to_string(si));
          auto const sh    = hex_encode(segs[si]);
          emit_raw(ind + "if constexpr (cg_has_seg_" + sh + "<" + tname + ">) {");
          ind += "  ";
          if (si + 1 < segs.size()) {
            emit_raw(ind + "using T" + std::to_string(si + 1) + " = std::remove_cvref_t<decltype(cg_seg_" + sh +
                     "(std::declval<" + tname + " const&>()))>;");
          } else {
            emit_raw(ind + "return true;");
          }
        }
        for (std::size_t si = segs.size(); si > 0; --si) {
          ind.resize(ind.size() - 2);
          emit_raw(ind + "}");
        }
        emit_raw("  return false;");
      }
      emit_raw("}");
      std::string expr = "o";
      for (auto const& seg : segs) {
        expr = "cg_seg_" + hex_encode(seg) + "(" + expr + ")";
      }
      emit_raw("template <class T>");
      emit_raw("inline decltype(auto) cg_path_" + ph + "(T const& o) {");
      emit_raw("  return " + expr + ";");
      emit_raw("}");
    }
    for (auto const& key : two_stage_keys_) {
      auto const kh    = hex_encode(key);
      auto const fname = "cg_get_" + kh;
      emit_raw("/**");
      emit_raw(" * @brief 値側に @p key が無ければルート側へフォールバックする二段解決ヘルパ");
      emit_raw(" * @details VM (bytecode_exec.hpp) の value → root 二段走査と同一の解決順。");
      emit_raw(" */");
      emit_raw("template <class V, class R>");
      emit_raw("inline decltype(auto) " + fname + "(V const& v, R const& r) {");
      emit_raw("  if constexpr (cg_has_path_" + kh + "<V>()) {");
      emit_raw("    return cg_path_" + kh + "(v);");
      emit_raw("  } else {");
      emit_raw("    return cg_path_" + kh + "(r);");
      emit_raw("  }");
      emit_raw("}");
    }
    for (auto const& key : loop_unknown_keys_) {
      auto const kh    = hex_encode(key);
      auto const fname = "cg_loop_get_" + kh;
      emit_raw("/**");
      emit_raw(" * @brief 未解決 loop.* を値側の実在フィールド走査で解決し、無ければ absent を呼ぶ");
      emit_raw(" * @details VM handle_emit_var / do_section のフィールド走査フォールバックと同一。");
      emit_raw(" *          callback の戻り値（制御状態 / expected）をそのまま返す。");
      emit_raw(" */");
      emit_raw("template <class V, class R, class F, class E>");
      emit_raw("inline decltype(auto) " + fname + "(V const& v, R const& r, F&& found, E&& absent) {");
      emit_raw("  if constexpr (cg_has_path_" + kh + "<V>()) {");
      emit_raw("    return found(cg_path_" + kh + "(v));");
      emit_raw("  } else if constexpr (cg_has_path_" + kh + "<R>()) {");
      emit_raw("    return found(cg_path_" + kh + "(r));");
      emit_raw("  } else {");
      emit_raw("    return absent();");
      emit_raw("  }");
      emit_raw("}");
      auto const tname = "cg_loop_truthy_" + kh;
      emit_raw("/**");
      emit_raw(" * @brief 未解決 loop.* を値側の実在フィールド走査で真偽評価する（式版）");
      emit_raw(" * @details VM eval_var_truthy の未知 loop.* フォールバック（実在フィールド走査）と同一規則。");
      emit_raw(" */");
      emit_raw("template <class V, class R>");
      emit_raw("inline bool " + tname + "(V const& v, R const& r) {");
      emit_raw("  if constexpr (cg_has_path_" + kh + "<V>()) {");
      emit_raw("    return cg_truthy(cg_path_" + kh + "(v));");
      emit_raw("  } else if constexpr (cg_has_path_" + kh + "<R>()) {");
      emit_raw("    return cg_truthy(cg_path_" + kh + "(r));");
      emit_raw("  } else {");
      emit_raw("    return false;");
      emit_raw("  }");
      emit_raw("}");
      auto const vname = "cg_loop_val_" + kh;
      emit_raw("/**");
      emit_raw(" * @brief 未解決 loop.* を値側 → ルート側の実在フィールド走査で比較用に取得する");
      emit_raw(" * @details 実在すれば参照を返し、無ければ空の std::optional<int>（未解決 = 常に偽）を返す。");
      emit_raw(" */");
      emit_raw("template <class V, class R>");
      emit_raw("inline decltype(auto) " + vname + "(V const& v, R const& r) {");
      emit_raw("  if constexpr (cg_has_path_" + kh + "<V>()) {");
      emit_raw("    return cg_path_" + kh + "(v);");
      emit_raw("  } else if constexpr (cg_has_path_" + kh + "<R>()) {");
      emit_raw("    return cg_path_" + kh + "(r);");
      emit_raw("  } else {");
      emit_raw("    return std::optional<int>{};");
      emit_raw("  }");
      emit_raw("}");
      auto const sname = "cg_loop_opt_size_" + kh;
      emit_raw("/**");
      emit_raw(" * @brief 未解決 loop.* の .size を値側 → ルート側の実在フィールド走査で取得する");
      emit_raw(" * @details 実在すれば std::optional<long long>(value_size(...))、無ければ std::nullopt を返す。");
      emit_raw(" */");
      emit_raw("template <class V, class R>");
      emit_raw("inline std::optional<long long> " + sname + "(V const& v, R const& r) {");
      emit_raw("  if constexpr (cg_has_path_" + kh + "<V>()) {");
      emit_raw("    return static_cast<long long>(value_size(cg_path_" + kh + "(v)));");
      emit_raw("  } else if constexpr (cg_has_path_" + kh + "<R>()) {");
      emit_raw("    return static_cast<long long>(value_size(cg_path_" + kh + "(r)));");
      emit_raw("  } else {");
      emit_raw("    return std::nullopt;");
      emit_raw("  }");
      emit_raw("}");
    }
    for (auto const& [bn, full] : binding_keys_) {
      auto const is_self    = (bn == full);
      auto const stripped   = is_self ? std::string{} : full.substr(bn.size() + 1);
      auto const fh         = hex_encode(full);
      auto const sh         = is_self ? std::string{} : hex_encode(stripped);
      auto const h          = hex_encode(bn + std::string{'\x1f'} + full);
      auto const fallback   = "cg_get_" + fh + "(cur, r)";
      emit_raw("/**");
      emit_raw(" * @brief ループ束縛（内包セクションの要素）を VM canonical 順と同一規則で解決する");
      emit_raw(" * @details binding_first 未確定（cg_bind_*）は現在要素のローカルパス（cur.full）を最優先し、");
      emit_raw(" *          無ければ束縛（v.stripped / 自己参照 v）、さらに無ければルート（r.full）へフォールバックする。");
      emit_raw(" *          binding_first 確定（cg_bind_bf_*）は束縛優先、root_fb_proven（cg_bind_p_*）はルート優先。");
      emit_raw(" *          スカラー/文字列/optional セクションは VM も束縛を作らないため通常二段解決にフォールバックする。");
      emit_raw(" */");
      emit_raw("template <class S, class C, class V, class R>");
      emit_raw("inline decltype(auto) cg_bind_" + h + "([[maybe_unused]] S const& sec, [[maybe_unused]] C const& cur, [[maybe_unused]] V const& v, [[maybe_unused]] R const& r) {");
      emit_raw("  if constexpr (cg_has_path_" + fh + "<C>()) {");
      emit_raw("    return cg_path_" + fh + "(cur);");
      emit_raw("  } else if constexpr (codegen_scalar_section_v<S> || codegen_string_section_v<S> || codegen_optional_section_v<S>) {");
      emit_raw("    return (" + fallback + ");");
      if (is_self) {
        emit_raw("  } else {");
        emit_raw("    return (v);");
      } else {
        emit_raw("  } else if constexpr (cg_has_path_" + sh + "<V>()) {");
        emit_raw("    return cg_path_" + sh + "(v);");
        emit_raw("  } else {");
        emit_raw("    return (" + fallback + ");");
      }
      emit_raw("  }");
      emit_raw("}");
      emit_raw("template <class S, class C, class V, class R>");
      emit_raw("inline decltype(auto) cg_bind_bf_" + h + "([[maybe_unused]] S const& sec, [[maybe_unused]] C const& cur, [[maybe_unused]] V const& v, [[maybe_unused]] R const& r) {");
      emit_raw("  if constexpr (codegen_scalar_section_v<S> || codegen_string_section_v<S> || codegen_optional_section_v<S>) {");
      emit_raw("    return (" + fallback + ");");
      if (is_self) {
        emit_raw("  } else {");
        emit_raw("    return (v);");
      } else {
        emit_raw("  } else if constexpr (cg_has_path_" + sh + "<V>()) {");
        emit_raw("    return cg_path_" + sh + "(v);");
        emit_raw("  } else {");
        emit_raw("    return (" + fallback + ");");
      }
      emit_raw("  }");
      emit_raw("}");
      emit_raw("template <class S, class C, class V, class R>");
      emit_raw("inline decltype(auto) cg_bind_p_" + h + "([[maybe_unused]] S const& sec, [[maybe_unused]] C const& cur, [[maybe_unused]] V const& v, [[maybe_unused]] R const& r) {");
      emit_raw("  if constexpr (cg_has_path_" + fh + "<R>()) {");
      emit_raw("    return cg_path_" + fh + "(r);");
      emit_raw("  } else if constexpr (cg_has_path_" + fh + "<C>()) {");
      emit_raw("    return cg_path_" + fh + "(cur);");
      emit_raw("  } else if constexpr (codegen_scalar_section_v<S> || codegen_string_section_v<S> || codegen_optional_section_v<S>) {");
      emit_raw("    return (" + fallback + ");");
      if (is_self) {
        emit_raw("  } else {");
        emit_raw("    return (v);");
      } else {
        emit_raw("  } else if constexpr (cg_has_path_" + sh + "<V>()) {");
        emit_raw("    return cg_path_" + sh + "(v);");
        emit_raw("  } else {");
        emit_raw("    return (" + fallback + ");");
      }
      emit_raw("  }");
      emit_raw("}");
      emit_raw("template <class S, class C, class V, class R>");
      emit_raw("inline decltype(auto) cg_bind_rhs_" + h + "([[maybe_unused]] S const& sec, [[maybe_unused]] C const& cur, [[maybe_unused]] V const& v, [[maybe_unused]] R const& r) {");
      emit_raw("  if constexpr (cg_has_path_" + fh + "<C>()) {");
      emit_raw("    return cg_path_" + fh + "(cur);");
      emit_raw("  } else if constexpr (cg_has_path_" + fh + "<R>()) {");
      emit_raw("    return cg_path_" + fh + "(r);");
      emit_raw("  } else if constexpr (codegen_scalar_section_v<S> || codegen_string_section_v<S> || codegen_optional_section_v<S>) {");
      emit_raw("    return (" + fallback + ");");
      if (is_self) {
        emit_raw("  } else {");
        emit_raw("    return (v);");
      } else {
        emit_raw("  } else if constexpr (cg_has_path_" + sh + "<V>()) {");
        emit_raw("    return cg_path_" + sh + "(v);");
        emit_raw("  } else {");
        emit_raw("    return (" + fallback + ");");
      }
      emit_raw("  }");
      emit_raw("}");
    }
    emit_raw("} // namespace " + cgns_name());
  }

  /** @brief ヘルパ関数の生成（共通ヘッダを使用するため不要） */
  void emit_escape_func() {}
  void emit_number_conv() {}
  void emit_filter_helpers() {}

  /**
   * @brief 出力先バッファ版レンダリング関数の先頭を生成
   * @details render(data, out) -> expected<void> のシグニチャと本体冒頭。
   *          既存の std::string を出力先として受け取りバッファを再利用する。
   *          任意の sink（callback_sink 等）にも対応する（テンプレート sink 方式）。
   * @param reserve_size 文字列バッファの事前確保サイズ（バイト）
   * @param declare_filtered フィルタバッファ _filtered を先頭で宣言するか
   */
  void emit_render_into_start(std::size_t reserve_size = 256, bool declare_filtered = false) {
    auto func_name = func_prefix_.empty() ? "render" : func_prefix_;
    emit_raw("");
    emit_raw("/**");
    emit_raw(" * @brief テンプレート文字列から生成されたレンダリング関数（バッファ再利用版）");
    emit_raw(" *");
    emit_raw(" * @details injamm_codegen によって自動生成された関数。");
    emit_raw(" *          出力先を引数で受け取る。std::string ならバッファを再利用し、");
    emit_raw(" *          injamm::detail::output_sink を満たす型（callback_sink 等）なら");
    emit_raw(" *          ストリーミング出力する。");
    emit_raw(" *");
    emit_raw(" * @tparam T    データ型（フィールドへのアクセスが必要）");
    emit_raw(" * @tparam Sink 出力先型（std::string または output_sink を満たす型）");
    emit_raw(" * @param data レンダリング対象のデータ");
    emit_raw(" * @param out  出力先（std::string なら内容はクリアされる）");
    emit_raw(" * @return 正常時: void。エラー時: error_ctx");
    emit_raw(" */");
    emit_raw("template <typename T, typename Sink = std::string>");
    emit_raw("  requires injamm::detail::output_sink<Sink>");
    emit_raw("[[nodiscard]] std::expected<void, injamm::error_ctx>");
    emit_raw(func_name + "([[maybe_unused]] const T& data, Sink& out) {");
    ++indent_;
    emit("if constexpr (std::is_same_v<Sink, std::string>) {");
    ++indent_;
    emit("out.clear();");
    if (reserve_size > 0) {
      emit("out.reserve(" + std::to_string(reserve_size) + ");");
    }
    --indent_;
    emit("}");
    if (declare_filtered) {
      // フィルタバッファは関数先頭で宣言し assign で再利用する
      // （ループ内フィルタで毎回アロケーションしないための工夫）
      emit("std::string _filtered;");
      emit("_filtered.reserve(64);");
    }
    emit("[[maybe_unused]] " + cgns_name() + "::control_slot _root_control;");
    emit_raw("");
  }

  /** @brief 出力先バッファ版レンダリング関数の末尾を生成 */
  void emit_render_into_end() {
    emit_raw("");
    emit("return {};");
    --indent_;
    emit_raw("}");
    emit_raw("");
  }

  /**
   * @brief アロケーション版レンダリング関数（ラッパー）を生成
   * @details render(data) -> expected<std::string>。
   *          内部で render(data, out) を呼び出し結果を返す。
   */
  void emit_render_wrapper_start() {
    auto func_name = func_prefix_.empty() ? "render" : func_prefix_;
    emit_raw("/**");
    emit_raw(" * @brief テンプレート文字列から生成されたレンダリング関数");
    emit_raw(" *");
    emit_raw(" * @details injamm_codegen によって自動生成された関数。");
    emit_raw(" *          バッファ再利用版 (render(data, out)) のラッパー。");
    emit_raw(" *");
    emit_raw(" * @tparam T データ型（フィールドへのアクセスが必要）");
    emit_raw(" * @param data レンダリング対象のデータ");
    emit_raw(" * @return 正常時: レンダリング結果文字列。エラー時: error_ctx");
    emit_raw(" *");
    emit_raw(" * @code");
    emit_raw(" *   // 使い方例:");
    emit_raw(" *   #include \"render.hpp\"");
    emit_raw(" *");
    emit_raw(" *   struct UserData { std::string name; int age; };");
    emit_raw(" *   UserData user{\"Alice\", 30};");
    emit_raw(" *   auto result = generated::render(user);");
    emit_raw(" *   if (result) std::cout << *result << std::endl;");
    emit_raw(" * @endcode");
    emit_raw(" */");
    emit_raw("template <typename T>");
    emit_raw("[[nodiscard]] std::expected<std::string, injamm::error_ctx>");
    emit_raw(func_name + "(const T& data) {");
    ++indent_;
    emit("std::string out;");
    emit("auto result = " + func_name + "(data, out);");
    emit("if (!result) return std::unexpected(result.error());");
    emit("return out;");
    --indent_;
    emit_raw("}");
    emit_raw("");
  }

  /**
   * @brief 名前付き partial のディスパッチ関数 render_partial を生成
   * @details 内部実装は partial エントリのインデックスでディスパッチし、
   *          公開 API render_partial<"name"> は !local のエントリのみ名前で解決する。
   *          partial がない場合は何も出力しない。
   *
   *          NTTP に injamm::fixed_string を使うことで、利用側は文字列リテラルで
   *          partial 名を指定できる。コンパイル時に if constexpr で解決されるため、
   *          該当ブランチ以外のコードは生成されない。
   */
  void emit_partial_dispatch(bc::bytecode const& bc) {
    partial_nodes_.clear();
    partial_target_ids_.clear();
    if (bc.partial_entries.empty()) return;
    constexpr std::size_t kNoTarget = no_partial_target();

    auto ensure_node = [&](bc::bytecode const* body) -> std::size_t {
      if (!body || body->instructions.empty()) return kNoTarget;
      auto it = std::find(partial_nodes_.begin(), partial_nodes_.end(), body);
      if (it != partial_nodes_.end()) return static_cast<std::size_t>(it - partial_nodes_.begin());
      auto const id = partial_nodes_.size();
      partial_nodes_.push_back(body);
      return id;
    };
    auto register_calls = [&](bc::bytecode const* owner) {
      auto get_or_create_targets = [&]() -> std::vector<std::size_t>& {
        auto& targets = partial_target_ids_[owner];
        if (targets.size() < owner->partial_entries.size())
          targets.resize(owner->partial_entries.size(), kNoTarget);
        return targets;
      };
      for (auto const& inst : owner->instructions) {
        if (inst.op != bc::opcode::call_partial) continue;
        if (inst.operand >= owner->partial_entries.size()) continue;
        auto const id = ensure_node(owner->partial_entries[inst.operand].bc.get());
        if (id != kNoTarget) get_or_create_targets()[inst.operand] = id;
      }
    };

    /* ルート本体の call_partial と公開 API の参照先を起点に、子 partial の
       call_partial を再帰的に辿って到達可能な partial 本体ノードだけを集める。
       子 bytecode のオペランドは子自身の partial_entries に対するローカル
       インデックスなので、親ノードごとにオペランド→グローバル ID を記録する。 */
    register_calls(&bc);

    struct api_partial_entry {
      std::string name;
      std::size_t body_id;
    };
    /** 公開 API の名前検索対象: ルートの !local を名前ごとに先頭 1 件だけ集める */
    std::vector<api_partial_entry> api_entries;
    for (auto const& pe : bc.partial_entries) {
      if (pe.local) continue;
      bool seen = false;
      for (auto const& e : api_entries) {
        if (e.name == pe.name) {
          seen = true;
          break;
        }
      }
      if (!seen) api_entries.push_back({pe.name, ensure_node(pe.bc.get())});
    }
    for (std::size_t ni = 0; ni < partial_nodes_.size(); ++ni) {
      auto const* owner = partial_nodes_[ni];
      register_calls(owner);
    }

    auto const impl_name = partial_impl_name();
    auto const tag_name = partial_tag_name();
    auto const prefixed_api_name = prefixed_partial_api_name();
    std::string known_constraint;
    for (auto const& entry : api_entries) {
      if (!known_constraint.empty()) {
        known_constraint += " || ";
      }
      known_constraint += "std::string_view(PartialName.data) == " + cpp_string(entry.name);
    }

    emit_raw("");
    emit_raw("/**");
    emit_raw(" * @brief 名前付き partial をレンダリングする内部実装");
    emit_raw(" *");
    emit_raw(" * @details 値 (value) とルート (root) を分けて受け取り、本体は");
    emit_raw(" *          「値 → ルート」の二段解決で生成される（VM handle_call_partial と同一）。");
    emit_raw(" *          ループ内から呼ばれたグローバル partial も現在の要素を優先して解決する。");
    emit_raw(" *          ディスパッチは partial 本体ノードのインデックスで行い、同名の local / 非 local を区別する。");
    emit_raw(" */");
    /* partial 間の相互参照・ネスト呼び出しのために前方宣言しておく */
    emit_raw("template <std::size_t PartialIndex, typename V, typename R, typename Sink>");
    emit_raw("  requires injamm::detail::output_sink<Sink>");
    emit_raw("[[nodiscard]] std::expected<void, injamm::error_ctx>");
    emit_raw(impl_name + "(const V& value, const R& root, const codegen_loop_context& _loop, const codegen_loop_context& _loop_parent, " +
             cgns_name() + "::control_slot& _root_control, Sink& out);");
    emit_raw("");
    emit_raw("template <std::size_t PartialIndex, typename V, typename R, typename Sink>");
    emit_raw("  requires injamm::detail::output_sink<Sink>");
    emit_raw("[[nodiscard]] std::expected<void, injamm::error_ctx>");
    emit_raw(impl_name + "([[maybe_unused]] const V& value, [[maybe_unused]] const R& root, [[maybe_unused]] const codegen_loop_context& _loop, [[maybe_unused]] const codegen_loop_context& _loop_parent, [[maybe_unused]] " +
             cgns_name() + "::control_slot& _root_control, [[maybe_unused]] Sink& out) {");
    ++indent_;

    /* if constexpr チェーン: 到達可能な partial 本体ノードのインデックスで分岐する。
       call_partial は親 bytecode ごとにノード ID へ解決済み。 */
    bool first = true;
    for (std::size_t i = 0; i < partial_nodes_.size(); ++i) {
      auto const* body = partial_nodes_[i];

      auto const index_lit = std::to_string(i) + "u";
      if (first) {
        emit("if constexpr (PartialIndex == " + index_lit + ") {");
        first = false;
      } else {
        emit("else if constexpr (PartialIndex == " + index_lit + ") {");
      }
      ++indent_;

      /* scope_depth_ などの状態を退避: 各 partial は独立した関数内部と同じ扱い。
         値スコープは value、ルートは root 引数になる。 */
      auto saved_scope   = scope_depth_;
      auto saved_blocks  = std::move(open_blocks_);
      auto saved_partial = in_partial_;
      scope_depth_ = 0;
      open_blocks_.clear();
      in_partial_ = true;
      precompute_control_ownership(*body);
      precompute_section_needs(*body);

      /* _filtered を使う partial はブロック先頭で宣言する（ループ内フィルタの再アロケーション回避） */
      if (uses_filtered(*body)) {
        emit("std::string _filtered;");
        emit("_filtered.reserve(64);");
      }
      precompute_index_loops(*body);

      emit_instruction_sequence(*body);

      emit("return {};");

      scope_depth_  = saved_scope;
      open_blocks_ = std::move(saved_blocks);
      in_partial_  = saved_partial;

      --indent_;
      emit_raw("}");
    }

    /* どの partial インデックスにも一致しなかった場合はエラーを返す */
    if (first) {
      emit("return std::unexpected(injamm::error_ctx{.ec = injamm::error_code::unknown_key, .custom_error_message = \"unknown partial index\"});");
    } else {
      emit("else {");
      ++indent_;
      emit("return std::unexpected(injamm::error_ctx{.ec = injamm::error_code::unknown_key, .custom_error_message = \"unknown partial index\"});");
      --indent_;
      emit_raw("}");
    }

    --indent_;
    emit_raw("}");

    /** 公開 API の本体: ルートの !local な名前を partial 本体ノード ID へコンパイル時解決する */
    auto emit_api_body = [&]() {
      emit("[[maybe_unused]] " + cgns_name() + "::control_slot _root_control;");
      bool api_first = true;
      for (auto const& entry : api_entries) {
        auto const cond = "std::string_view(PartialName.data) == " + cpp_string(entry.name);
        if (api_first) {
          emit("if constexpr (" + cond + ") {");
          api_first = false;
        } else {
          emit("else if constexpr (" + cond + ") {");
        }
        ++indent_;
        if (entry.body_id == kNoTarget) {
          /* VM の名前指定 render と同じく、先頭一致した !local エントリの本体が未コンパイルなら syntax_error */
          emit("return std::unexpected(injamm::error_ctx{.ec = injamm::error_code::syntax_error, .custom_error_message = \"partial body not compiled\"});");
        } else {
          emit("return " + impl_name + "<" + std::to_string(entry.body_id) + "u>(data, data, codegen_loop_context{}, codegen_loop_context{}, _root_control, out);");
        }
        --indent_;
        emit("}");
      }
      if (api_first) {
        emit("return std::unexpected(injamm::error_ctx{.ec = injamm::error_code::unknown_key, .custom_error_message = \"unknown partial: \" + std::string(PartialName.data)});");
      } else {
        emit("else {");
        ++indent_;
        emit("return std::unexpected(injamm::error_ctx{.ec = injamm::error_code::unknown_key, .custom_error_message = \"unknown partial: \" + std::string(PartialName.data)});");
        --indent_;
        emit("}");
      }
    };

    if (!api_entries.empty()) {
      /* partial 名が一致する overload だけを有効化し、同一名前空間の複数ヘッダでも
         内部 dispatcher と public API が衝突しないようにする。 */
      emit_raw("");
      emit_raw("struct " + tag_name + " {};");
      emit_raw("");
    }

    if (prefixed_api_name != "render_partial") {
      /* prefix 付き API は名前空間内で明示選択するための入口。local は名前検索しない */
      emit_raw("template <injamm::fixed_string PartialName, typename T, typename Sink = std::string>");
      emit_raw("  requires injamm::detail::output_sink<Sink>");
      emit_raw("[[nodiscard]] std::expected<void, injamm::error_ctx>");
      emit_raw(prefixed_api_name + "([[maybe_unused]] const T& data, [[maybe_unused]] Sink& out) {");
      ++indent_;
      emit_api_body();
      --indent_;
      emit_raw("}");
      emit_raw("");
    }

    if (!api_entries.empty()) {
      emit_raw("/**");
      emit_raw(" * @brief 名前付き partial を NTTP で指定してレンダリングする");
      emit_raw(" *");
      emit_raw(" * @details injamm_codegen によって自動生成された関数。");
      emit_raw(" *          PartialName に partial 名を NTTP 文字列として渡す。");
      emit_raw(" *          存在しない名前の場合は unknown_key エラーを返す。");
      emit_raw(" *");
      emit_raw(" * @tparam T          データ型");
      emit_raw(" * @tparam PartialName partial 名（fixed_string 互換 NTTP）");
      emit_raw(" * @tparam Sink       出力先型（std::string または output_sink を満たす型）");
      emit_raw(" * @param data レンダリング対象のデータ");
      emit_raw(" * @param out  出力先バッファ（内容は追記される）");
      emit_raw(" * @return 正常時: void。エラー時: error_ctx");
      emit_raw(" *");
      emit_raw(" * @code");
      emit_raw(" *   // 使い方例:");
      emit_raw(" *   std::string out;");
      emit_raw(" *   auto result = generated::render_partial<\"header\">(data, out);");
      emit_raw(" * @endcode");
      emit_raw(" */");
      emit_raw("template <injamm::fixed_string PartialName, typename T, typename Sink = std::string>");
      emit_raw("  requires injamm::detail::output_sink<Sink> && (" + known_constraint + ")");
      emit_raw("        && std::same_as<" + tag_name + ", " + tag_name + ">");
      emit_raw("[[nodiscard]] std::expected<void, injamm::error_ctx>");
      emit_raw("render_partial([[maybe_unused]] const T& data, [[maybe_unused]] Sink& out) {");
      ++indent_;
      if (prefixed_api_name != "render_partial") {
        emit("return " + prefixed_api_name + "<PartialName>(data, out);");
      } else {
        emit_api_body();
      }
      --indent_;
      emit_raw("}");
      emit_raw("");
    }

    /* 公開 API の未知 partial は従来どおり unknown_key を返す。
       各名前空間につき一度だけ定義し、別 prefix の生成ヘッダは上記の
       制約付き overload だけを追加する。 */
    auto const fallback_guard = partial_fallback_guard_name();
    emit_raw("#ifndef " + fallback_guard);
    emit_raw("#define " + fallback_guard);
    emit_raw("template <injamm::fixed_string PartialName, typename T, typename Sink = std::string>");
    emit_raw("  requires injamm::detail::output_sink<Sink>");
    emit_raw("[[nodiscard]] std::expected<void, injamm::error_ctx>");
    emit_raw("render_partial(const T&, Sink&) {");
    ++indent_;
    emit("return std::unexpected(injamm::error_ctx{.ec = injamm::error_code::unknown_key, "
         ".custom_error_message = \"unknown partial: \" + std::string(PartialName.data)});");
    --indent_;
    emit_raw("}");
    emit_raw("#endif // " + fallback_guard);
    emit_raw("");
  }

  /** @brief フッタ（名前空間クローズ + インクルードガード終了）を生成 */
  void emit_footer() {
    emit_raw("} // namespace " + namespace_);
    auto const guard = header_guard_name();
    emit_raw("");
    emit_raw("#endif // " + guard);
  }

  void precompute_control_ownership(bc::bytecode const& bc) {
    control_ownership_.clear();
    next_control_id_ = 0;
    struct control_block {
      int id;
      bool owns_value_scope;
    };
    std::vector<control_block> stack;
    auto parent_id = [&]() { return stack.empty() ? 0 : stack.back().id; };
    auto channel_for = [](int id) { return id == 0 ? std::string{"_root_control"} : "_control" + std::to_string(id); };
    auto push = [&](bc::instruction const& inst, block_syntax_kind syntax, bool owns_value_scope) {
      auto const id = ++next_control_id_;
      control_ownership_.emplace(&inst, control_ownership{
        .syntax = syntax,
        .id = id,
        .local_channel = channel_for(id),
      });
      stack.push_back({id, owns_value_scope});
      if (owns_value_scope) ++scope_depth_;
    };
    auto close = [&]() {
      if (stack.empty()) return;
      if (stack.back().owns_value_scope) --scope_depth_;
      stack.pop_back();
    };
    auto push_condition = [&](bc::instruction const& inst) {
      auto const pid = parent_id();
      auto const id = ++next_control_id_;
      control_ownership_.emplace(&inst, control_ownership{
        .syntax = block_syntax_kind::condition,
        .id = id,
      });
      stack.push_back({pid, false});
    };
    scope_depth_ = 0;
    for (auto const& inst : bc.instructions) {
      switch (inst.op) {
        case bc::opcode::emit_section:
          push(inst, block_syntax_kind::section, true);
          break;
        case bc::opcode::emit_inverted:
          push(inst, block_syntax_kind::inverted, false);
          break;
        case bc::opcode::emit_if:
        case bc::opcode::emit_if_not:
        case bc::opcode::emit_if_or:
        case bc::opcode::emit_if_and:
        case bc::opcode::emit_if_eq:
        case bc::opcode::emit_if_ne:
        case bc::opcode::emit_if_gt:
        case bc::opcode::emit_if_gte:
        case bc::opcode::emit_if_lt:
        case bc::opcode::emit_if_lte:
        case bc::opcode::emit_if_filtered:
          push_condition(inst);
          break;
        case bc::opcode::emit_at_section:
        case bc::opcode::emit_at_inverted:
          push_condition(inst);
          break;
        case bc::opcode::emit_else:
          break;
        case bc::opcode::emit_end:
          close();
          break;
        case bc::opcode::emit_endif:
          close();
          break;
        default:
          break;
      }
    }
    scope_depth_ = 0;
  }

  template <bc::opcode>
  static constexpr bool always_false_opcode = false;

  /**
   * @brief opcode ごとの制御影響解析（全 bc_opcode をコンパイル時に網羅）
   * @details 生成コードの emit_expected_check / error_return_statement / 制御移動経路と
   *          対応させる。call_partial は参照先 partial 本体の解析結果へ再帰する。
   *          bc_opcode を追加した場合は下の if constexpr 列を更新しないと
   *          static_assert でコンパイルエラーになる。
   */
  template <bc::opcode Op>
  bytecode_effects instruction_effects_for(bc::instruction const& inst, bc::bytecode const& bc) {
    bytecode_effects fx;
    if constexpr (Op == bc::opcode::emit_break) {
      fx.break_requested = true;
    } else if constexpr (Op == bc::opcode::emit_continue) {
      fx.continue_requested = true;
    } else if constexpr (Op == bc::opcode::resolve_filtered) {
      auto const& ref = bc.var_refs[inst.operand2];
      if ((ref.filter_flags & 2) != 0) {  // format ロードは invalid_format を返し得る
        fx.failed = true;
      } else if (!ref.is_explicit_root &&
                 injamm::detail::classify_special_var(ref.key) != injamm::detail::special_var_kind::none &&
                 std::string_view{ref.key}.starts_with("loop.")) {
        fx.failed = true;  // 未解決 loop.* フィルタは unknown_key を返し得る
      }
    } else if constexpr (Op == bc::opcode::filter_int) {
      auto const kind = static_cast<injamm::detail::int_filter>(inst.operand2);
      if (kind == injamm::detail::int_filter::mod || kind == injamm::detail::int_filter::div) fx.failed = true;
    } else if constexpr (Op == bc::opcode::emit_var_size) {
      auto const& ref = bc.var_refs[inst.operand];
      if (!ref.is_explicit_root &&
          (injamm::detail::classify_special_var(ref.key) != injamm::detail::special_var_kind::none ||
           classify_loop_parent_meta(ref) != loop_parent_meta_kind::none)) {
        fx.failed = true;
      }
    } else if constexpr (Op == bc::opcode::call_partial) {
      if (inst.operand < bc.partial_entries.size()) {
        auto const& entry = bc.partial_entries[inst.operand];
        if (entry.bc && !entry.bc->instructions.empty()) fx = bytecode_effects_of(*entry.bc);
      }
    } else if constexpr (Op == bc::opcode::emit_literal || Op == bc::opcode::emit_var || Op == bc::opcode::emit_var_raw ||
                         Op == bc::opcode::emit_section || Op == bc::opcode::emit_end || Op == bc::opcode::emit_inverted ||
                         Op == bc::opcode::emit_at_index || Op == bc::opcode::emit_at_first || Op == bc::opcode::emit_at_last ||
                         Op == bc::opcode::emit_if || Op == bc::opcode::emit_if_eq || Op == bc::opcode::emit_if_ne ||
                         Op == bc::opcode::emit_if_gt || Op == bc::opcode::emit_if_gte || Op == bc::opcode::emit_if_lt ||
                         Op == bc::opcode::emit_if_lte || Op == bc::opcode::emit_else || Op == bc::opcode::emit_endif ||
                         Op == bc::opcode::emit_at_section || Op == bc::opcode::emit_at_inverted || Op == bc::opcode::emit_litvar ||
                         Op == bc::opcode::emit_litvar_raw || Op == bc::opcode::emit_at_root || Op == bc::opcode::emit_at_root_field ||
                         Op == bc::opcode::emit_at_root_field_raw || Op == bc::opcode::emit_at_key || Op == bc::opcode::emit_this ||
                         Op == bc::opcode::filter_string || Op == bc::opcode::filter_float || Op == bc::opcode::emit_filtered ||
                         Op == bc::opcode::emit_filtered_raw || Op == bc::opcode::emit_if_filtered || Op == bc::opcode::emit_at_index1 ||
                         Op == bc::opcode::emit_at_size || Op == bc::opcode::emit_if_or || Op == bc::opcode::emit_if_and ||
                         Op == bc::opcode::emit_if_not || Op == bc::opcode::halt) {
      // 制御通知・実行時エラーを発生させない命令
    } else {
      static_assert(always_false_opcode<Op>,
                    "新しい bc_opcode が追加されました: instruction_effects_for に制御影響の解析を追加してください");
    }
    return fx;
  }

  /**
   * @brief opcode ごとのハンドラ表を生成し、新 opcode の解析漏れをコンパイル時に検出する
   * @details halt までの全数値をテンプレート実体化するため、halt より前に opcode を追加すると
   *          対応する instruction_effects_for が無い場合に static_assert で失敗する。
   */
  bytecode_effects instruction_effects(bc::instruction const& inst, bc::bytecode const& bc) {
    using effect_handler = bytecode_effects (code_generator::*)(bc::instruction const&, bc::bytecode const&);
    static constexpr auto handlers = []<std::size_t... I>(std::index_sequence<I...>) {
      return std::array<effect_handler, sizeof...(I)>{
          &code_generator::template instruction_effects_for<static_cast<bc::opcode>(I)>...};
    }(std::make_index_sequence<static_cast<std::size_t>(bc::opcode::halt) + 1>{});
    auto const idx = static_cast<std::size_t>(inst.op);
    if (idx >= handlers.size()) return {};
    return (this->*handlers[idx])(inst, bc);
  }

  /** @brief バイトコード本体の制御影響を返す（partial 再帰込み・メモ化） */
  bytecode_effects bytecode_effects_of(bc::bytecode const& bc) {
    if (auto it = effects_cache_.find(&bc); it != effects_cache_.end()) return it->second;
    if (!effects_visiting_.insert(&bc).second) return {.failed = true, .break_requested = true, .continue_requested = true};
    bytecode_effects fx;
    for (auto const& inst : bc.instructions) {
      auto const ie = instruction_effects(inst, bc);
      fx.failed             = fx.failed || ie.failed;
      fx.break_requested    = fx.break_requested || ie.break_requested;
      fx.continue_requested = fx.continue_requested || ie.continue_requested;
    }
    effects_visiting_.erase(&bc);
    effects_cache_.emplace(&bc, fx);
    return fx;
  }

  /**
   * @brief 各セクション本体 / else で必要な break/continue/failed 通知を事前解析する
   * @details ネストしたセクション内の制御移動・エラーも保守的に外側のセクションへ伝播させる。
   *          これにより不要な control_slot 初期化・分岐チェック・エラー伝播を省略できる。
   */
  void precompute_section_needs(bc::bytecode const& bc) {
    section_needs_.clear();
    struct frame {
      const bc::instruction* inst;
      section_control_needs needs;
      bool record;
    };
    std::vector<frame> stack;
    for (auto const& inst : bc.instructions) {
      auto const fx = instruction_effects(inst, bc);
      section_control_needs const inst_needs{fx.break_requested, fx.continue_requested, fx.failed};
      if (inst_needs.any()) {
        for (auto& f : stack) {
          f.needs.break_requested = f.needs.break_requested || inst_needs.break_requested;
          f.needs.continue_requested = f.needs.continue_requested || inst_needs.continue_requested;
          f.needs.failed = f.needs.failed || inst_needs.failed;
        }
      }
      if (inst.op == bc::opcode::emit_section || inst.op == bc::opcode::emit_inverted) {
        stack.push_back({&inst, {}, true});
      } else if (inst.op == bc::opcode::emit_at_section || inst.op == bc::opcode::emit_at_inverted) {
        /** emit_at_section / emit_at_inverted も emit_end で閉じるため、親セクションの
         *  誤 pop を防ぐためのフレームとして積む（制御チャネルは持たない）。 */
        stack.push_back({&inst, {}, false});
      } else if (inst.op == bc::opcode::emit_end) {
        if (!stack.empty()) {
          if (stack.back().record) section_needs_.emplace(stack.back().inst, stack.back().needs);
          stack.pop_back();
        }
      }
    }
  }

  /** @brief セクション開始命令の制御通知要否を返す */
  section_control_needs const& section_needs_for(const bc::instruction* inst) const {
    static constexpr section_control_needs empty{};
    if (!inst) return empty;
    auto it = section_needs_.find(inst);
    return it == section_needs_.end() ? empty : it->second;
  }

  /** @brief partial 本体ノード ID が実行時エラーを返し得るか */
  bool partial_body_may_fail(std::size_t id) {
    return id < partial_nodes_.size() && bytecode_effects_of(*partial_nodes_[id]).failed;
  }

  /**
   * @brief ループ本体がインデックス変数 (_iN/_sizeN) を参照する emit_section を事前収集
   * @details @index/@first/@last/@size および loop.is_first/is_last 系
   *          (emit_at_section/emit_at_inverted) を本体に含むセクションを事前収集する。
   *          生成側は optional/スカラー分岐では親 context を継承し、コンテナ分岐だけを
   *          インデックス形式にする。ネストでは値スコープをすべて走査して、実際に
   *          コンテナとなる最内の分岐へ正しい VM ループ情報を渡す。
   * @param bc 解析対象のバイトコード
   */
  void precompute_index_loops(bc::bytecode const& bc) {
    index_loops_ = metadata_index_loops_;
    struct section_block {
      const bc::instruction* inst;
      bool is_section;
      bool in_else;
    };
    std::vector<section_block> stack;
    auto mark_enclosing_loops = [&]() {
      for (auto const& block : stack) {
        if (block.is_section && !block.in_else) index_loops_.insert(block.inst);
      }
    };
    for (auto const& inst : bc.instructions) {
      auto op = inst.op;
      if (op == bc::opcode::emit_section) {
        auto const& ref = bc.var_refs[inst.operand2];
        if (uses_known_loop_meta(ref)) {
          mark_enclosing_loops();
        }
        stack.push_back({&inst, true, false});
      }
      else if (op == bc::opcode::emit_inverted) {
        auto const& ref = bc.var_refs[inst.operand2];
        if (uses_known_loop_meta(ref)) {
          mark_enclosing_loops();
        }
        stack.push_back({&inst, false, false});
      }
      else if (op == bc::opcode::emit_at_index || op == bc::opcode::emit_at_index1 ||
               op == bc::opcode::emit_at_first || op == bc::opcode::emit_at_last ||
               op == bc::opcode::emit_at_size) {
        mark_enclosing_loops();
      }
      else if (op == bc::opcode::emit_at_section || op == bc::opcode::emit_at_inverted) {
        mark_enclosing_loops();
        stack.push_back({&inst, false, false});
      }
      else if (op == bc::opcode::emit_if || op == bc::opcode::emit_if_not ||
               op == bc::opcode::emit_if_or || op == bc::opcode::emit_if_and) {
        auto const& ref = bc.var_refs[inst.operand2];
        if (uses_loop_special_context(ref)) {
          mark_enclosing_loops();
        }
        if (op == bc::opcode::emit_if_or || op == bc::opcode::emit_if_and) {
          auto const& rhs = bc.var_refs[inst.operand3];
          if (uses_loop_special_context(rhs)) {
            mark_enclosing_loops();
          }
        }
        stack.push_back({&inst, false, false});
      }
      else if (op == bc::opcode::emit_var || op == bc::opcode::emit_var_raw ||
               op == bc::opcode::emit_var_size) {
        auto const& ref = bc.var_refs[inst.operand];
        if (uses_known_loop_meta(ref)) {
          mark_enclosing_loops();
        }
      }
      else if (op == bc::opcode::emit_litvar || op == bc::opcode::emit_litvar_raw) {
        auto const& ref = bc.var_refs[inst.operand2];
        if (uses_known_loop_meta(ref)) {
          mark_enclosing_loops();
        }
      }
      else if (op == bc::opcode::resolve_filtered) {
        auto const& ref = bc.var_refs[inst.operand2];
        if (uses_known_loop_meta(ref)) {
          mark_enclosing_loops();
        }
      }
      else if (op == bc::opcode::emit_if_eq || op == bc::opcode::emit_if_ne ||
               op == bc::opcode::emit_if_gt || op == bc::opcode::emit_if_gte ||
               op == bc::opcode::emit_if_lt || op == bc::opcode::emit_if_lte) {
        auto const& ref = bc.var_refs[inst.operand2];
        if (comparison_needs_loop_context(ref)) {
          mark_enclosing_loops();
        }
        stack.push_back({&inst, false, false});
      }
      else if (op == bc::opcode::emit_if_filtered) {
        stack.push_back({&inst, false, false});
      }
      else if (op == bc::opcode::call_partial) {
        mark_enclosing_loops();
      }
      else if (op == bc::opcode::emit_else) {
        if (!stack.empty() && stack.back().is_section) stack.back().in_else = true;
      }
      else if (op == bc::opcode::emit_end) {
        if (!stack.empty()) stack.pop_back();
      }
      else if (op == bc::opcode::emit_endif) {
        if (!stack.empty() && !stack.back().is_section) stack.pop_back();
      }
    }
  }

  /** @brief 単一 upper/lower フィルタ 3 命令を 1 パス出力へ融合できるか */
  bool is_fusable_cased_filter(std::size_t i, bc::bytecode const& bc) const {
    if (i + 2 >= bc.instructions.size()) return false;
    auto const& r = bc.instructions[i];
    if (r.op != bc::opcode::resolve_filtered || r.operand != 1) return false;
    auto const& f = bc.instructions[i + 1];
    if (f.op != bc::opcode::filter_string) return false;
    auto const kind = static_cast<injamm::detail::string_filter>(f.operand2);
    if (kind != injamm::detail::string_filter::upper && kind != injamm::detail::string_filter::lower) return false;
    auto const& e = bc.instructions[i + 2];
    if (e.op != bc::opcode::emit_filtered && e.op != bc::opcode::emit_filtered_raw) return false;
    if (r.operand2 >= bc.var_refs.size()) return false;
    auto const& ref = bc.var_refs[r.operand2];
    if (ref.is_size_ref || ref.is_loop_parent || ref.filter_flags != 0) return false;
    if (injamm::detail::classify_special_var(ref.key) != injamm::detail::special_var_kind::none) return false;
    if (injamm::detail::parse_string_literal(ref.key).has_value()) return false;
    return true;
  }

  /** @brief resolve_filtered + filter_string(upper/lower) + emit_filtered[_raw] を直接出力へ融合する */
  bool try_emit_fused_cased_filter(std::size_t i, bc::bytecode const& bc) {
    if (!is_fusable_cased_filter(i, bc)) return false;
    auto const& r     = bc.instructions[i];
    auto const& f     = bc.instructions[i + 1];
    auto const& e     = bc.instructions[i + 2];
    auto const& ref   = bc.var_refs[r.operand2];
    bool const  upper = static_cast<injamm::detail::string_filter>(f.operand2) == injamm::detail::string_filter::upper;
    bool const  raw   = e.op == bc::opcode::emit_filtered_raw;
    auto const  acc   = resolve_value_access(ref);
    emit(std::string("codegen_append_cased<") + (upper ? "true" : "false") + ", " + (raw ? "true" : "false") + ">(out, " + acc + ");");
    return true;
  }

  /**
   * @brief バイトコードが _filtered バッファを使用するか判定
   * @details 融合対象の単一 upper/lower トリプレットは _filtered を使わないため除外する。
   * @param bc 判定対象のバイトコード
   * @return _filtered を使用する場合は true
   */
  bool uses_filtered(bc::bytecode const& bc) const {
    for (std::size_t i = 0; i < bc.instructions.size();) {
      if (is_fusable_cased_filter(i, bc)) {
        i += 3;
        continue;
      }
      if (bc.instructions[i].op == bc::opcode::resolve_filtered) return true;
      ++i;
    }
    return false;
  }

  /**
   * @brief 補間値（変数・セクション内アイテム等）を出力する命令の数を数える
   * @details reserve の過小見積もりを防ぐため、リテラル長に加えて補間値の推定サイズを
   *          加算する。実行時の値サイズは不明なので、1値あたりの定数（k_interp_estimate）
   *          で安全な過大見積もりを行う。
   * @param bc 判定対象のバイトコード
   * @return 補間値出力命令の総数
   */
  std::size_t count_interpolations(bc::bytecode const& bc) {
    // ループ内の補間も1回として数える。reserve はヒントであり、
    // 実出力超過時は string が自動拡張される。過小見積もり（再確保）の回避が主目的。
    std::size_t n = 0;
    for (auto const& inst : bc.instructions) {
      switch (inst.op) {
        case bc::opcode::emit_var:
        case bc::opcode::emit_var_raw:
        case bc::opcode::emit_litvar:
        case bc::opcode::emit_litvar_raw:
        case bc::opcode::emit_at_root:
        case bc::opcode::emit_at_root_field:
        case bc::opcode::emit_at_root_field_raw:
        case bc::opcode::emit_at_key:
        case bc::opcode::emit_this:
        case bc::opcode::emit_filtered:
        case bc::opcode::emit_filtered_raw:
          ++n;
          break;
        default:
          break;
      }
    }
    return n;
  }

  /**
   * @brief 二段解決ヘルパの生成に必要なキーの収集と、ルート引数が必要なラムダの特定を行う
   * @details emit_header は render 関数本体の出力前に呼ばれるため、二段解決が
   *          必要なキーを出力前に確定させておく必要がある。エミッタと同じ規則で
   *          命令列を走査し（ブロック種別スタックでループ深度を追跡）、
   *          値スコープ相対参照になるキーを収集する。
   *
   *          あわせて、二段解決セクションのディスパッチ（if constexpr requires
   *          ガード）がジェネリックラムダ内に出力される場合、その else 側
   *          （ルート式.キー）がクロージャ構築時に検証されてコンパイルエラーに
   *          なる（Clang / MSVC）のを防ぐため、当該ディスパッチを含むラムダに
   *          ルート引数（_rtN）を持たせることをマーキングする。
   * @param bc 解析対象のバイトコード（partial 本体は再帰的に走査する）
   * @param in_partial partial 本体の走査か
   * @param depth 現在の値スコープ深度
   */
  void collect_two_stage_keys(bc::bytecode const& bc, bool in_partial, int depth) {
    struct pc_block {
      bool is_section;              /**< セクション（ラムダ + ループ深度を持つ）か */
      bool is_inv;                  /**< 逆セクション（ラムダを持つ）か */
      const bc::instruction* inst;  /**< 開始命令（マーキングのキー） */
      bool has_else;                /**< {{else}} に入った（深度を親に戻済み）か */
      std::string binding;          /**< セクション束縛名（emit_section のみ。{{else}} 中は無効） */
    };
    std::vector<pc_block> blocks;
    /** loop.* special（既知メタ・未解決とも）は値側のフィールド走査ヘルパ経由で参照する
     *  （比較テキスト等の var_ref は対象外） */
    auto collect_loop_unknown = [&](bc::var_ref const& ref) {
      if (ref.is_explicit_root) return;
      if (std::string_view{ref.key}.starts_with("loop.") &&
          injamm::detail::classify_special_var(ref.key) != injamm::detail::special_var_kind::none) {
        loop_unknown_keys_.insert(ref.key);
      }
    };
    /** ループ束縛（内包セクションの要素）への参照を収集する（resolve_binding_access と同一規則） */
    auto collect_binding = [&](bc::var_ref const& ref) {
      if (ref.is_loop_parent || ref.is_explicit_root ||
          injamm::detail::classify_special_var(ref.key) != injamm::detail::special_var_kind::none) {
        return;
      }
      for (auto it = blocks.rbegin(); it != blocks.rend(); ++it) {
        if (it->binding.empty() || it->has_else) continue;
        auto const& bn = it->binding;
        if (ref.key == bn ||
            (ref.key.size() > bn.size() && ref.key.starts_with(bn) && ref.key[bn.size()] == '.')) {
          if (ref.is_size_ref && ref.key == bn && !ref.binding_first) continue;
          binding_keys_.emplace(bn, ref.key);
          two_stage_keys_.insert(ref.key); /**< フォールバックヘルパ cg_get_* を確実に生成 */
          return;
        }
      }
    };
    auto value_relative = [&](bc::var_ref const& ref) {
      if (ref.is_loop_parent || ref.is_explicit_root ||
          injamm::detail::classify_special_var(ref.key) != injamm::detail::special_var_kind::none) {
        return false;
      }
      return in_partial || (depth > 0 && ref.root_fallback != injamm::detail::root_fb_proven);
    };
    /** 二段解決ディスパッチが属するラムダ（スタック上を外側へ探して最初のラムダ持ちブロック）にルート引数をマーキング */
    auto mark_enclosing_lambda = [&]() {
      for (auto it = blocks.rbegin(); it != blocks.rend(); ++it) {
        if (it->is_section) {
          if (it->has_else) root_param_else_.insert(it->inst);
          else              root_param_main_.insert(it->inst);
          return;
        }
        if (it->is_inv) {
          root_param_inv_.insert(it->inst);
          return;
        }
      }
    };
    auto mark_enclosing_index_loop = [&]() {
      for (auto const& block : blocks) {
        if (block.is_section && !block.has_else) metadata_index_loops_.insert(block.inst);
      }
    };
    for (auto const& inst : bc.instructions) {
      switch (inst.op) {
        case bc::opcode::emit_section: {
          auto const& ref = bc.var_refs[inst.operand2];
          register_field_path(ref.key);
          collect_loop_unknown(ref);
          collect_binding(ref);
          if (value_relative(ref)) {
            two_stage_keys_.insert(ref.key);
            mark_enclosing_lambda();  // ディスパッチはこの命令の emit_end に出力される
          }
          blocks.push_back({true, false, &inst, false, ref.key});
          ++depth;
          break;
        }
        case bc::opcode::emit_inverted: {
          auto const& ref = bc.var_refs[inst.operand2];
          register_field_path(ref.key);
          collect_loop_unknown(ref);
          collect_binding(ref);
          if (value_relative(ref)) two_stage_keys_.insert(ref.key);  // ヘルパ呼び出しのみ（マーキング不要）
          blocks.push_back({false, true, &inst, false, {}});
          break;
        }
        case bc::opcode::resolve_filtered: {
          auto const& ref = bc.var_refs[inst.operand2];
          register_field_path(ref.key);
          collect_loop_unknown(ref);
          collect_binding(ref);
          if (value_relative(ref)) two_stage_keys_.insert(ref.key);
          break;
        }
        case bc::opcode::emit_at_section:
        case bc::opcode::emit_at_inverted:
        case bc::opcode::emit_if_filtered:
          blocks.push_back({false, false, nullptr, false, {}});
          break;
        case bc::opcode::emit_if:
        case bc::opcode::emit_if_not: {
          auto const& ref = bc.var_refs[inst.operand2];
          register_field_path(ref.key);
          collect_loop_unknown(ref);
          collect_binding(ref);
          if (value_relative(ref)) two_stage_keys_.insert(ref.key);
          blocks.push_back({false, false, nullptr, false, {}});
          break;
        }
        case bc::opcode::emit_if_eq:
        case bc::opcode::emit_if_ne:
        case bc::opcode::emit_if_gt:
        case bc::opcode::emit_if_gte:
        case bc::opcode::emit_if_lt:
        case bc::opcode::emit_if_lte: {
          auto const& ref = bc.var_refs[inst.operand2];
          register_field_path(ref.key);
          collect_loop_unknown(ref);
          collect_binding(ref);
          if (value_relative(ref)) two_stage_keys_.insert(ref.key);
          if (static_cast<injamm::detail::compare_operand_kind>(ref.compare_rhs_kind) ==
                  injamm::detail::compare_operand_kind::variable ||
              static_cast<injamm::detail::compare_operand_kind>(ref.compare_rhs_kind) ==
                  injamm::detail::compare_operand_kind::field) {
            auto rhs_ref = make_compare_rhs_ref(ref);
            if (rhs_ref.key.size() > 5 && rhs_ref.key.ends_with(".size") &&
                (rhs_ref.is_explicit_root ||
                 injamm::detail::classify_special_var(rhs_ref.key) == injamm::detail::special_var_kind::none)) {
              rhs_ref.key.resize(rhs_ref.key.size() - 5);
              rhs_ref.has_dot        = rhs_ref.key.find('.') != std::string::npos;
              rhs_ref.is_loop_parent = !rhs_ref.is_explicit_root && std::string_view{rhs_ref.key}.starts_with("loop.parent.");
              rhs_ref.is_size_ref    = true;
            }
            register_field_path(rhs_ref.key);
            collect_loop_unknown(rhs_ref);
            collect_binding(rhs_ref);
            if (value_relative(rhs_ref)) two_stage_keys_.insert(rhs_ref.key);
          }
          if (comparison_needs_loop_context(ref)) {
            mark_enclosing_index_loop();
          }
          blocks.push_back({false, false, nullptr, false, {}});
          break;
        }
        case bc::opcode::emit_if_or:
        case bc::opcode::emit_if_and: {
          auto const& lhs = bc.var_refs[inst.operand2];
          auto const& rhs = bc.var_refs[inst.operand3];
          register_field_path(lhs.key);
          register_field_path(rhs.key);
          collect_loop_unknown(lhs);
          collect_loop_unknown(rhs);
          collect_binding(lhs);
          collect_binding(rhs);
          if (value_relative(lhs)) two_stage_keys_.insert(lhs.key);
          if (value_relative(rhs)) two_stage_keys_.insert(rhs.key);
          blocks.push_back({false, false, nullptr, false, {}});
          break;
        }
        case bc::opcode::emit_else:
          if (!blocks.empty() && blocks.back().is_section) {
            blocks.back().has_else = true;
            --depth;  // else 本体は親コンテキスト（bytecode_compile.hpp と同一）
            if (depth < 0) depth = 0;
          }
          break;
        case bc::opcode::emit_end:
          if (!blocks.empty()) {
            auto blk = blocks.back();
            blocks.pop_back();
            if (blk.is_section && !blk.has_else) --depth;
            if (depth < 0) depth = 0;
          }
          break;
        case bc::opcode::emit_endif:
          if (!blocks.empty() && !blocks.back().is_section && !blocks.back().is_inv) blocks.pop_back();
          break;
        case bc::opcode::emit_var:
        case bc::opcode::emit_var_raw:
        case bc::opcode::emit_var_size:
          register_field_path(bc.var_refs[inst.operand].key);
          collect_loop_unknown(bc.var_refs[inst.operand]);
          collect_binding(bc.var_refs[inst.operand]);
          if (value_relative(bc.var_refs[inst.operand])) two_stage_keys_.insert(bc.var_refs[inst.operand].key);
          break;
        case bc::opcode::emit_litvar:
        case bc::opcode::emit_litvar_raw:
          register_field_path(bc.var_refs[inst.operand2].key);
          collect_loop_unknown(bc.var_refs[inst.operand2]);
          collect_binding(bc.var_refs[inst.operand2]);
          if (value_relative(bc.var_refs[inst.operand2])) two_stage_keys_.insert(bc.var_refs[inst.operand2].key);
          break;
        case bc::opcode::emit_at_root_field:
        case bc::opcode::emit_at_root_field_raw:
          register_field_path(bc.var_refs[inst.operand].key);
          break;
        default:
          break;
      }
    }
    for (auto const& pe : bc.partial_entries) {
      if (pe.bc) collect_two_stage_keys(*pe.bc, true, 0);
    }
  }

  void emit_section_dispatch(open_block const& block, bc::bytecode const& bc) {
    auto const control_type = cgns_name() + "::control_slot";
    auto const idx = std::to_string(block.idx);
    auto const local_slot = "_loop_control" + std::to_string(block.control_id);
    auto const body = "_body" + std::to_string(block.seq);
    auto const else_body = block.else_seq ? "_else" + std::to_string(block.else_seq) : std::string{};
    auto const root_args = block.root_param ? (", " + block.call_root) : std::string{};
    auto const needs = section_needs_for(block.inst);
    bool const use_slot = needs.any();
    auto const channel = use_slot ? local_slot : block.parent_control;
    auto const scalar_call = [&](std::string const& item) {
      /** scalar/optional セクションは VM でループ状態を作らないため、
       *  現在ループは外側の文脈（call_loop）のまま、親はその親になる。 */
      return body + "(" + item + ", " + block.call_loop + ", " + parent_loop_context_expr() + ", " +
             block.parent_control + root_args + ")";
    };
    auto const else_call = [&]() {
      if (else_body.empty()) return std::string{};
      auto call = else_body + "(" + block.parent_control;
      if (block.else_root_param) call += ", " + block.call_root;
      return call + ")";
    };
    /** .size セクション（{{#items.size}}）: サイズが非ゼロなら本体を親と同じ値で 1 回呼ぶ
     *  （VM do_section の is_size_ref 分岐と同一。コンテナ反復は行わない） */
    if (bc.var_refs[block.inst->operand2].is_size_ref) {
      auto const& sref = bc.var_refs[block.inst->operand2];
      std::string cond_expr;
      if (!sref.is_explicit_root &&
          (sref.is_loop_parent || injamm::detail::classify_special_var(sref.key) != injamm::detail::special_var_kind::none)) {
        cond_expr = cgns_name() + "::cg_loop_opt_size_" + hex_encode(sref.key) + "(" + block.call_value + ", " + block.call_root + ").value_or(0) != 0";
      } else {
        cond_expr = "value_size(" + resolve_value_access(sref) + ") != 0";
      }
      emit("if (" + cond_expr + ") {");
      ++indent_;
      emit(scalar_call(block.idx > 1 ? "_item" + std::to_string(block.idx - 1) : (in_partial_ ? "value" : "data")) + ";");
      if (needs.failed) emit_error_propagate(block.parent_control);
      --indent_;
      emit(std::string{"}"} + (block.else_seq ? " else {" : ""));
      if (block.else_seq) {
        ++indent_;
        if (use_slot) emit_else_propagate(else_call());
        else emit(else_call() + ";");
        --indent_;
        emit("}");
      }
      return;
    }
    auto const container_loop = [&](std::string const& access) {
      if (use_slot) emit("[[maybe_unused]] " + control_type + " " + local_slot + ";");
      if (block.indexed) {
        emit("auto _size" + idx + " = " + cgns_name() + "::cg_container_size(" + access + ");");
        emit("if constexpr (requires { " + access + "[std::size_t{}]; }) {");
        ++indent_;
        emit("for (std::size_t _i" + idx + " = 0; _i" + idx + " < _size" + idx + "; ++_i" + idx + ") {");
        ++indent_;
        if (use_slot) emit(local_slot + " = {};");
        emit(body + "(" + access + "[_i" + idx + "], codegen_loop_context{true, _i" + idx +
             ", _size" + idx + "}, " + block.call_loop + ", " + channel + root_args + ");");
        if (needs.break_requested) emit("if (" + local_slot + ".break_requested) break;");
        if (needs.continue_requested) emit("if (" + local_slot + ".continue_requested) continue;");
        if (needs.failed) emit("if (" + local_slot + ".failed) break;");
        --indent_;
        emit("}");
        --indent_;
        emit("} else {");
        ++indent_;
        /** 非ランダムアクセス: イテレータとカウンタを同時に進める（O(n)） */
        emit("std::size_t _i" + idx + " = 0;");
        emit("for (auto _it" + idx + " = " + access + ".begin(); _it" + idx + " != " + access + ".end(); ++_it" + idx + ", ++_i" + idx + ") {");
        ++indent_;
        if (use_slot) emit(local_slot + " = {};");
        emit(body + "(" + cgns_name() + "::cg_elem_of(" + access + ", _it" + idx + "), codegen_loop_context{true, _i" + idx +
             ", _size" + idx + "}, " + block.call_loop + ", " + channel + root_args + ");");
        if (needs.break_requested) emit("if (" + local_slot + ".break_requested) break;");
        if (needs.continue_requested) emit("if (" + local_slot + ".continue_requested) continue;");
        if (needs.failed) emit("if (" + local_slot + ".failed) break;");
        --indent_;
        emit("}");
        --indent_;
        emit("}");
      } else {
        emit("for (auto _it" + std::to_string(block.seq) + " = " + access + ".begin(); _it" +
             std::to_string(block.seq) + " != " + access + ".end(); ++_it" + std::to_string(block.seq) + ") {");
        ++indent_;
        if (use_slot) emit(local_slot + " = {};");
        emit(body + "(" + cgns_name() + "::cg_elem_of(" + access + ", _it" + std::to_string(block.seq) + "), " + block.call_loop + ", " +
             block.call_loop + ", " + channel + root_args + ");");
        if (needs.break_requested) emit("if (" + local_slot + ".break_requested) break;");
        if (needs.failed) emit("if (" + local_slot + ".failed) break;");
        --indent_;
        emit("}");
      }
    };
    auto dispatch_of = [&](std::string const& access) {
      emit("if constexpr (codegen_unsupported_string_v<decltype(" + access + ")>) {");
      ++indent_;
      emit("static_assert(!codegen_unsupported_string_v<decltype(" + access +
           ")>, \"raw char arrays and volatile C strings are not supported in codegen sections\");");
      --indent_;
      emit("} else if constexpr (codegen_string_section_v<decltype(" + access + ")>) {");
      ++indent_;
      emit("if (!value_empty(" + access + ")) {");
      ++indent_;
      if (use_slot) emit(control_type + " " + local_slot + " = {};");
      auto const string_scope =
        block.idx > 1 ? "_item" + std::to_string(block.idx - 1) : (in_partial_ ? "value" : "data");
      /** VM の文字列セクションは新しいループ状態（guard）を作るため、親は外側の現在ループ */
      emit(body + "(" + string_scope + ", codegen_loop_context{true, 0, 0}, " + block.call_loop + ", " + channel +
           root_args + ");");
      if (needs.failed) emit_error_propagate(local_slot);
      --indent_;
      emit(std::string{"}"} + (block.else_seq ? " else {" : ""));
      if (block.else_seq) {
        ++indent_;
        if (use_slot) emit_else_propagate(else_call());
        else emit(else_call() + ";");
        --indent_;
        emit("}");
      }
      --indent_;
      emit("} else if constexpr (codegen_optional_section_v<decltype(" + access + ")>) {");
      ++indent_;
      emit("if (" + access + ".has_value()) {");
      ++indent_;
      emit(scalar_call("*" + access) + ";");
      if (needs.failed) emit_error_propagate(block.parent_control);
      --indent_;
      emit(std::string{"}"} + (block.else_seq ? " else {" : ""));
      if (block.else_seq) {
        ++indent_;
        if (use_slot) emit_else_propagate(else_call());
        else emit(else_call() + ";");
        --indent_;
        emit("}");
      }
      --indent_;
      emit("} else if constexpr (codegen_scalar_section_v<decltype(" + access + ")>) {");
      ++indent_;
      emit("if (static_cast<bool>(" + access + ")) {");
      ++indent_;
      emit(scalar_call(
        (block.idx > 1 ? "_item" + std::to_string(block.idx - 1) : (in_partial_ ? "value" : "data"))) + ";");
      if (needs.failed) emit_error_propagate(block.parent_control);
      --indent_;
      emit(std::string{"}"} + (block.else_seq ? " else {" : ""));
      if (block.else_seq) {
        ++indent_;
        if (use_slot) emit_else_propagate(else_call());
        else emit(else_call() + ";");
        --indent_;
        emit("}");
      }
      --indent_;
      emit("#if INJAMM_CODEGEN_HAS_GLAZE");
      emit("} else if constexpr (codegen_reflectable_section_v<decltype(" + access + ")>) {");
      ++indent_;
      emit_reflectable_section(block, bc, access);
      --indent_;
      emit("#endif");
      emit("} else {");
      ++indent_;
      if (block.filtered) {
        emit_filtered_section(block, bc);
      } else if (block.else_seq) {
        emit("if (value_empty(" + access + ")) {");
        ++indent_;
        if (use_slot) emit_else_propagate(else_call());
        else emit(else_call() + ";");
        --indent_;
        emit("} else {");
        ++indent_;
        container_loop(access);
        if (needs.failed) emit_error_propagate(local_slot);
        --indent_;
        emit("}");
      } else {
        container_loop(access);
        if (needs.failed) emit_error_propagate(local_slot);
      }
      --indent_;
      emit("}");
    };
    if (block.inst) {
      auto const& sec_ref = bc.var_refs[block.inst->operand2];
      /** loop.* special（未解決 loop.* と loop.parent.* の両方）の value→root フィールド走査。
       *  VM do_section は実在すれば通常セクション、無ければ falsy（else 側）として扱う。
       *  本体の制御移動（break/continue）は callback の外へ伝播する必要があるため、
       *  callback は「制御移動したか」を expected<bool> で返し、呼び出し側で外側の
       *  return 文へ変換する。 */
      auto emit_loop_field_dispatch = [&] {
        auto const seq_str = std::to_string(block.seq);
        auto const lf = "_lf" + seq_str;
        auto const stat = "_lf_stat" + seq_str;
        in_loop_unknown_dispatch_ = true;
        emit("auto " + stat + " = " + cgns_name() + "::cg_loop_get_" + hex_encode(sec_ref.key) + "(" +
             block.call_value + ", " + block.call_root + ", [&](const auto& " + lf +
             ") -> std::expected<bool, injamm::error_ctx> {");
        ++indent_;
        if (block.filtered) {
          auto fblk = block;
          fblk.access = lf;
          fblk.container_access = lf;
          emit_filtered_section(fblk, bc);
        } else {
          dispatch_of(lf);
        }
        emit("return false;");
        --indent_;
        emit("}, [&]() -> std::expected<bool, injamm::error_ctx> {");
        ++indent_;
        if (block.else_seq) {
          if (use_slot) emit_else_propagate(else_call());
          else emit(else_call() + ";");
        }
        emit("return false;");
        --indent_;
        emit("});");
        in_loop_unknown_dispatch_ = false;
        emit("if (!" + stat + ") " + error_return_statement(stat));
        emit("if (" + stat + ".value()) " + control_return_statement());
        if (needs.failed) emit_error_propagate(block.parent_control);
      };
      /** loop.parent.* メタデータセクション（{{#loop.parent.is_first}} 等）:
       *  VM do_section と同じく「親ループが実在するときだけ」親ループ文脈の真偽で
       *  本体を 1 回だけ実行し、親が無ければ実在フィールド走査へフォールバックする */
      auto const lp_meta = classify_loop_parent_meta(sec_ref);
      auto const parent_ctx = parent_loop_context_expr();
      if (!sec_ref.is_explicit_root && sec_ref.is_loop_parent && lp_meta != loop_parent_meta_kind::none &&
          lp_meta != loop_parent_meta_kind::unknown && parent_ctx != "codegen_loop_context{}") {
        emit("if (" + parent_ctx + ".active) {");
        ++indent_;
        emit("if (" + resolve_if_access(sec_ref) + ") {");
        ++indent_;
        emit(scalar_call(block.call_value) + ";");
        if (needs.failed) emit_error_propagate(block.parent_control);
        --indent_;
        if (block.else_seq) {
          emit("} else {");
          ++indent_;
          emit(else_call() + ";");
          if (needs.failed) emit_error_propagate(block.parent_control);
          --indent_;
        }
        emit("}");
        --indent_;
        emit("} else {");
        ++indent_;
        emit_loop_field_dispatch();
        --indent_;
        emit("}");
        return;
      }
      if (!sec_ref.is_explicit_root && (is_loop_unknown_ref(sec_ref) || sec_ref.is_loop_parent)) {
        emit_loop_field_dispatch();
        return;
      }
    }
    dispatch_of(block.access);
  }

  /** @brief リフレクタブル構造体セクション（VM run_section_on_field の ct_glz_reflectable 分岐と同一） */
  void emit_reflectable_section(open_block const& block, bc::bytecode const& bc, std::string const& access) {
    auto const control_type = cgns_name() + "::control_slot";
    auto const seq = std::to_string(block.seq);
    auto const local_slot = "_loop_control" + std::to_string(block.control_id);
    auto const body = "_body" + seq;
    auto const root_args = block.root_param ? (", " + block.call_root) : std::string{};
    auto const needs = section_needs_for(block.inst);
    bool const use_slot = needs.any();
    auto const channel = use_slot ? local_slot : block.parent_control;
    auto const& ref = bc.var_refs[block.inst->operand2];
    auto const op_count = static_cast<std::size_t>(ref.section_op_count);
    bool bwd = false;
    bool has_join = false;
    bool window_ok = op_count > 0;
    std::string join_separator;
    std::string ops_list;
    for (std::uint8_t si = 0; si < ref.section_op_count; ++si) {
      auto const& sop = ref.section_ops[si];
      if (si > 0) ops_list += ", ";
      ops_list += "{" + std::to_string(static_cast<unsigned>(sop.kind)) + "u, " +
                  std::to_string(sop.arg) + ", " + std::to_string(sop.arg2) + "}";
      switch (sop.kind) {
        case injamm::detail::section_filter_op_kind::reverse:
          bwd = !bwd;
          break;
        case injamm::detail::section_filter_op_kind::join:
          has_join = true;
          join_separator.assign(sop.str_arg1.data(), sop.str_arg1.size());
          break;
        case injamm::detail::section_filter_op_kind::take:
        case injamm::detail::section_filter_op_kind::skip:
        case injamm::detail::section_filter_op_kind::take_last:
        case injamm::detail::section_filter_op_kind::skip_last:
          break;
        default:
          window_ok = false;
          break;
      }
    }
    emit("{");
    ++indent_;
    emit("using _sec_type" + seq + " = std::remove_cvref_t<decltype(" + access + ")>;");
    emit("constexpr std::size_t _sec_size" + seq + " = ::glz::reflect<_sec_type" + seq + ">::size;");
    emit("if constexpr (_sec_size" + seq + " != 0) {");
    ++indent_;
    emit("auto const& _sec_val" + seq + " = " + access + ";");
    emit("auto _fields" + seq + " = injamm::detail::glz_prepare_fields(_sec_val" + seq + ");");
    if (op_count > 0) {
      emit("constexpr cg_section_op _ops" + seq + "[] = {" + ops_list + "};");
      if (window_ok) {
        emit("constexpr auto _win" + seq + " = cg_section_window(_ops" + seq + ", " + std::to_string(op_count) +
             ", _sec_size" + seq + ");");
        emit("constexpr auto _count" + seq + " = _win" + seq + ".count();");
      } else {
        emit("const auto _count" + seq + " = cg_kept_count(_ops" + seq + ", " + std::to_string(op_count) +
             ", _sec_size" + seq + ");");
      }
    } else {
      emit("constexpr std::size_t _count" + seq + " = _sec_size" + seq + ";");
    }
    if (use_slot) emit("[[maybe_unused]] " + control_type + " " + local_slot + ";");
    emit("std::size_t _i" + seq + " = 0;");
    bool const need_stop = needs.break_requested || needs.failed;
    if (need_stop) emit("bool _stop" + seq + " = false;");
    emit("[&]<std::size_t... I>(std::index_sequence<I...>) {");
    ++indent_;
    emit("([&] {");
    ++indent_;
    if (need_stop) emit("if (_stop" + seq + ") return;");
    if (bwd)
      emit("constexpr std::size_t _src = ::glz::reflect<_sec_type" + seq + ">::size - 1u - I;");
    else
      emit("constexpr std::size_t _src = I;");
    if (op_count > 0) {
      if (window_ok)
        emit("if constexpr (_src < _win" + seq + ".begin || _src >= _win" + seq + ".end) return;");
      else
        emit("if (!cg_kept(_ops" + seq + ", " + std::to_string(op_count) + ", _src, _sec_size" + seq +
             ")) return;");
    }
    emit("auto const& _f = injamm::detail::glz_field_at<_src>(_fields" + seq + ");");
    if (use_slot) emit(local_slot + " = {};");
    if (has_join) emit("_jbuf" + seq + ".clear();");
    emit("const codegen_loop_context _loop" + seq + "{true, _i" + seq + ", _count" + seq + "};");
    emit(body + "(_f, _loop" + seq + ", " + block.call_loop + ", " + channel + root_args + ");");
    emit("++_i" + seq + ";");
    /** VM はエラー時に join 出力をフラッシュせず即エラーを返す */
    if (needs.failed) emit("if (" + local_slot + ".failed) { _stop" + seq + " = true; return; }");
    if (has_join) {
      if (needs.continue_requested)
        emit("if (!" + local_slot + ".continue_requested && !_jbuf" + seq + ".empty()) {");
      else
        emit("if (!_jbuf" + seq + ".empty()) {");
      ++indent_;
      if (!join_separator.empty()) {
        emit("if (_jr" + seq + ") out.append(" + cpp_string(join_separator) + ", " +
             std::to_string(join_separator.size()) + "u);");
      }
      emit("out.append(_jbuf" + seq + ");");
      if (!join_separator.empty()) emit("_jr" + seq + " = true;");
      --indent_;
      emit("}");
    }
    if (needs.break_requested) emit("if (" + local_slot + ".break_requested) { _stop" + seq + " = true; return; }");
    if (needs.continue_requested) emit("if (" + local_slot + ".continue_requested) return;");
    --indent_;
    emit("}(), ...);");
    --indent_;
    emit("}(std::make_index_sequence<_sec_size" + seq + ">{});");
    if (needs.failed) emit_error_propagate(local_slot);
    --indent_;
    emit("}");
    --indent_;
    emit("}");
  }

  void emit_filtered_section(open_block const& block, bc::bytecode const& bc) {
    auto const& ref = bc.var_refs[block.inst->operand2];
    auto const access = block.container_access.empty() ? block.access : block.container_access;
    auto const idx = std::to_string(block.idx);
    auto const control_type = cgns_name() + "::control_slot";
    auto const local_slot = "_loop_control" + std::to_string(block.control_id);
    auto const body = "_body" + std::to_string(block.seq);
    auto const else_body = block.else_seq ? "_else" + std::to_string(block.else_seq) : std::string{};
    auto const root_args = block.root_param ? (", " + block.call_root) : std::string{};
    auto const else_call = [&]() {
      if (else_body.empty()) return std::string{};
      auto call = else_body + "(" + block.parent_control;
      if (block.else_root_param) call += ", " + block.call_root;
      return call + ")";
    };
    auto const needs = section_needs_for(block.inst);
    bool const use_slot = needs.any();
    auto const channel = use_slot ? local_slot : block.parent_control;
    auto const op_count = static_cast<std::size_t>(ref.section_op_count);
    std::string join_separator;
    bool has_join = false;
    bool bwd = false;
    bool window_ok = op_count > 0;
    for (std::uint8_t si = 0; si < ref.section_op_count; ++si) {
      auto const& sop = ref.section_ops[si];
      switch (sop.kind) {
        case injamm::detail::section_filter_op_kind::reverse:
          bwd = !bwd;
          break;
        case injamm::detail::section_filter_op_kind::join:
          /** 最後の join 指定が有効（VM fold_section_ops と同一）。空区切り join("") も有効。 */
          has_join = true;
          join_separator.assign(sop.str_arg1.data(), sop.str_arg1.size());
          break;
        case injamm::detail::section_filter_op_kind::take:
        case injamm::detail::section_filter_op_kind::skip:
        case injamm::detail::section_filter_op_kind::take_last:
        case injamm::detail::section_filter_op_kind::skip_last:
          break;
        default:
          window_ok = false;
          break;
      }
    }
    if (use_slot) emit("[[maybe_unused]] " + control_type + " " + local_slot + ";");
    if (block.else_seq) {
      emit("if (value_empty(" + access + ")) {");
      ++indent_;
      if (use_slot) emit_else_propagate(else_call());
      else emit(else_call() + ";");
      --indent_;
      emit("} else {");
      ++indent_;
    }
    auto emit_error_check = [&]() {
      if (needs.break_requested) emit("if (" + local_slot + ".break_requested) break;");
      if (needs.failed) emit("if (" + local_slot + ".failed) break;");
    };
    /** join バッファ（VM do_section と同一規則）: 本体出力を _jbuf に退避し、
     *  描画出力の間だけ区切りを挟む（末尾 continue 時に trailing delimiter を残さない） */
    auto const jbuf = "_jbuf" + std::to_string(block.seq);
    auto const jr = "_jr" + std::to_string(block.seq);
    auto emit_join_pre = [&]() {
      if (has_join) emit(jbuf + ".clear();");
    };
    auto emit_join_flush = [&]() {
      if (!has_join) return;
      /** VM と同一規則: continue した要素は出力も区切りも破棄し、非空出力の間だけ区切りを挿入 */
      if (needs.continue_requested)
        emit("if (!" + local_slot + ".continue_requested && !" + jbuf + ".empty()) {");
      else
        emit("if (!" + jbuf + ".empty()) {");
      ++indent_;
      /** NUL を含む区切りも切断されないよう明示バイト長で append する（先頭要素の前には区切りを出さない） */
      if (!join_separator.empty()) {
        emit("if (" + jr + ") out.append(" + cpp_string(join_separator) + ", " + std::to_string(join_separator.size()) + "u);");
      }
      emit("out.append(" + jbuf + ");");
      if (!join_separator.empty()) emit(jr + " = true;");
      --indent_;
      emit("}");
    };
    emit("{");
    ++indent_;
    emit("auto _size" + idx + " = " + cgns_name() + "::cg_container_size(" + access + ");");
    if (op_count > 0) {
      /** ops を constexpr 配列として出力し、連続窓に畳み込める場合は O(n_ops) の窓計算のみ使う */
      std::string ops_list;
      for (std::uint8_t si = 0; si < ref.section_op_count; ++si) {
        auto const& sop = ref.section_ops[si];
        if (si > 0) ops_list += ", ";
        ops_list += "{" + std::to_string(static_cast<unsigned>(sop.kind)) + "u, " +
                    std::to_string(sop.arg) + ", " + std::to_string(sop.arg2) + "}";
      }
      emit("constexpr cg_section_op _ops" + idx + "[] = {" + ops_list + "};");
      if (window_ok) {
        emit("const auto _win" + idx + " = cg_section_window(_ops" + idx + ", " + std::to_string(op_count) +
             ", _size" + idx + ");");
        emit("const auto _count" + idx + " = _win" + idx + ".count();");
      } else {
        emit("const auto _count" + idx + " = cg_kept_count(_ops" + idx + ", " +
             std::to_string(op_count) + ", _size" + idx + ");");
      }
    } else {
      emit("const auto _count" + idx + " = _size" + idx + ";");
    }
    emit("std::size_t _i" + idx + " = 0;");
    auto emit_loop_body = [&](std::string const& abs_expr) {
      emit("const auto& _item" + idx + " = _elem" + idx + "(" + abs_expr + ");");
      emit("const codegen_loop_context _loop" + idx + "{true, _i" + idx + ", _count" + idx + "};");
      if (use_slot) emit(local_slot + " = {};");
      emit_join_pre();
      emit(body + "(_item" + idx + ", _loop" + idx + ", " + block.call_loop + ", " + channel + root_args + ");");
      emit_join_flush();
      emit_error_check();
      /** continue しても loop.index は消費する（VM の for (++ls.index) と同一） */
      emit("++_i" + idx + ";");
      if (needs.continue_requested) emit("if (" + local_slot + ".continue_requested) continue;");
    };
    /** 連続窓なら直接 [begin,end) を走査し、stride 混在時は cg_kept で元シーケンスを走査する */
    auto emit_kept_loop = [&]() {
      if (window_ok) {
        if (bwd) {
          emit("for (std::size_t _abs" + idx + " = _win" + idx + ".end; _abs" + idx + " > _win" + idx + ".begin; --_abs" + idx + ") {");
          ++indent_;
          emit_loop_body("_abs" + idx + " - 1");
          --indent_;
          emit("}");
        } else {
          emit("for (std::size_t _abs" + idx + " = _win" + idx + ".begin; _abs" + idx + " < _win" + idx + ".end; ++_abs" + idx + ") {");
          ++indent_;
          emit_loop_body("_abs" + idx);
          --indent_;
          emit("}");
        }
      } else if (bwd) {
        emit("for (std::size_t _abs" + idx + " = _size" + idx + "; _abs" + idx + " > 0 && _i" + idx + " < _count" + idx + "; --_abs" + idx + ") {");
        ++indent_;
        emit("if (!cg_kept(_ops" + idx + ", " + std::to_string(op_count) + ", _abs" + idx + " - 1, _size" + idx + ")) continue;");
        emit_loop_body("_abs" + idx + " - 1");
        --indent_;
        emit("}");
      } else {
        emit("for (std::size_t _abs" + idx + " = 0; _abs" + idx + " < _size" + idx + " && _i" + idx + " < _count" + idx + "; ++_abs" + idx + ") {");
        ++indent_;
        if (op_count > 0) {
          emit("if (!cg_kept(_ops" + idx + ", " + std::to_string(op_count) + ", _abs" + idx + ", _size" + idx + ")) continue;");
        }
        emit_loop_body("_abs" + idx);
        --indent_;
        emit("}");
      }
    };
    emit("if constexpr (requires { " + access + "[std::size_t{}]; }) {");
    ++indent_;
    emit("auto _elem" + idx + " = [&](std::size_t _pos) -> decltype(auto) { return (" + access + "[_pos]); };");
    emit_kept_loop();
    --indent_;
    emit("} else {");
    ++indent_;
    emit("if (_count" + idx + " > 0) {");
    ++indent_;
    emit("std::vector<decltype(" + access + ".begin())> _temp" + idx + ";");
    if (window_ok) {
      emit("_temp" + idx + ".reserve(_count" + idx + ");");
      emit("std::size_t _cpos" + idx + " = 0;");
      emit("for (auto _cit" + idx + " = " + access + ".begin(); _cit" + idx + " != " + access + ".end() && _cpos" + idx +
           " < _win" + idx + ".end; ++_cit" + idx + ", ++_cpos" + idx + ") {");
      ++indent_;
      emit("if (_cpos" + idx + " >= _win" + idx + ".begin) _temp" + idx + ".push_back(_cit" + idx + ");");
      --indent_;
      emit("}");
      emit("auto _elem" + idx + " = [&](std::size_t _pos) -> decltype(auto) { return (" +
           cgns_name() + "::cg_elem_of(" + access + ", _temp" + idx + "[_pos - _win" + idx + ".begin])); };");
    } else {
      emit("_temp" + idx + ".reserve(_size" + idx + ");");
      emit("for (auto _cit" + idx + " = " + access + ".begin(); _cit" + idx + " != " + access + ".end(); ++_cit" + idx + ") _temp" + idx + ".push_back(_cit" + idx + ");");
      emit("auto _elem" + idx + " = [&](std::size_t _pos) -> decltype(auto) { return (" +
           cgns_name() + "::cg_elem_of(" + access + ", _temp" + idx + "[_pos])); };");
    }
    emit_kept_loop();
    --indent_;
    emit("}");
    --indent_;
    emit("}");
    if (block.else_seq) {
      --indent_;
      emit("}");
    }
    if (needs.failed) emit_error_propagate(local_slot);
    --indent_;
    emit("}");
  }

  /**
   * @brief 個々のバイトコード命令を C++ コードに変換
   * @param inst 変換する命令
   * @param bc 含まれるバイトコード（リテラル・変数参照テーブルへのアクセス用）
   */
  void emit_instruction(bc::instruction const& inst, bc::bytecode const& bc) {
    auto op = inst.op;

    if (op == bc::opcode::emit_literal) {
      emit("out.append(" + cpp_string(bc.literals[inst.operand]) + ", " + std::to_string(bc.literals[inst.operand].size()) + "u);");
    }
    else if (op == bc::opcode::emit_var) {
      auto const& ref = bc.var_refs[inst.operand];
      if (!emit_loop_parent_value(ref, false)) {
        emit_value_ref("html_escape_append_value(out, ", ");", ref);
      }
    }
    else if (op == bc::opcode::emit_var_raw) {
      auto const& ref = bc.var_refs[inst.operand];
      if (!emit_loop_parent_value(ref, true)) {
        emit_value_ref("append_value(out, ", ");", ref);
      }
    }
    else if (op == bc::opcode::emit_section) {
      auto const& ref = bc.var_refs[inst.operand2];
      auto access = resolve_value_access(ref);
      auto container_access = resolve_value_access(ref);
      auto const call_loop = loop_context_expr();
      auto const call_value = value_expr();
      auto const ownership = control_ownership_.at(&inst);
      ++scope_depth_;
      auto idx = std::to_string(scope_depth_);
      auto seq = ++lambda_seq_;
      bool rpm = root_param_main_.count(&inst) != 0;
      std::string params = "([[maybe_unused]] const auto& _item" + idx + ", [[maybe_unused]] const codegen_loop_context& _loop" + idx +
                           ", [[maybe_unused]] const codegen_loop_context& _loopp" + idx +
                           ", [[maybe_unused]] " + cgns_name() + "::control_slot& " + ownership.local_channel;
      std::string call_root = root_for_emit();
      if (rpm) {
        params += ", [[maybe_unused]] const auto& _rt" + std::to_string(seq);
        cur_root_ = "_rt" + std::to_string(seq);
      }
      /** join セクション: 本体出力をスクラッチへ退避し、描画出力の間だけ区切りを挟む
       *  （VM do_section の join バッファリングと同一規則。末尾 continue 時に
       *  trailing delimiter を残さない）。body 内の out はスクラッチへ shadow する。 */
      bool const has_join = [&] {
        for (std::uint8_t si = 0; si < ref.section_op_count; ++si)
          if (ref.section_ops[si].kind == injamm::detail::section_filter_op_kind::join) return true;
        return false;
      }();
      if (has_join) {
        emit("std::string _jbuf" + std::to_string(seq) + ";");
        emit("[[maybe_unused]] bool _jr" + std::to_string(seq) + " = false;");
      }
      emit("auto _body" + std::to_string(seq) + " = [&]" + params + ") {");
      ++indent_;
      if (has_join) {
        emit("std::string& out = _jbuf" + std::to_string(seq) + ";");
      }
      open_block blk{
        .syntax = ownership.syntax,
        .phase = block_phase::main,
        .control_id = ownership.id,
        .local_control = ownership.local_channel,
        .parent_control = active_control_channel(),
        .access = access,
        .container_access = container_access,
        .idx = scope_depth_,
        .seq = seq,
        .root_param = rpm,
        .call_root = call_root,
        .call_loop = call_loop,
        .call_value = call_value,
        .binding_name = ref.key,
        .loop_expr = "_loop" + idx,
        .parent_expr = "_loopp" + idx,
        .indexed = index_loops_.count(&inst) != 0,
        .inst = &inst,
        .filtered = ref.section_op_count > 0,
      };
      open_blocks_.push_back(std::move(blk));
    }
    else if (op == bc::opcode::emit_at_section) {
      auto kind = inst.operand2;
      auto const loop = loop_context_expr();
      if (kind == 0) {
        emit("if (" + loop + ".active && " + loop + ".index > 0) {");
      } else if (kind == 1) {
        emit("if (" + loop + ".active && " + loop + ".index == 0) {");
      } else if (kind == 2) {
        emit("if (" + loop + ".active && " + loop + ".index + 1 == " + loop + ".size) {");
      } else if (kind == 3) {
        emit("if (" + loop + ".active) {");
      } else if (kind == 4) {
        emit("if (" + loop + ".active && " + loop + ".size != 0) {");
      } else {
        emit("if (false) {");
      }
      ++indent_;
      auto const& ownership = control_ownership_.at(&inst);
      open_blocks_.push_back({
        .syntax = block_syntax_kind::at_condition,
        .control_id = ownership.id,
      });
    }
    else if (op == bc::opcode::emit_at_inverted) {
      auto kind = inst.operand2;
      auto const loop = loop_context_expr();
      if (kind == 0) {
        emit("if (!" + loop + ".active || " + loop + ".index == 0) {");
      } else if (kind == 1) {
        emit("if (!" + loop + ".active || " + loop + ".index > 0) {");
      } else if (kind == 2) {
        emit("if (!" + loop + ".active || " + loop + ".index + 1 != " + loop + ".size) {");
      } else if (kind == 3) {
        emit("if (!" + loop + ".active) {");
      } else if (kind == 4) {
        emit("if (!" + loop + ".active || " + loop + ".size == 0) {");
      } else {
        emit("if (false) {");
      }
      ++indent_;
      auto const& ownership = control_ownership_.at(&inst);
      open_blocks_.push_back({
        .syntax = block_syntax_kind::at_condition,
        .control_id = ownership.id,
      });
    }
    else if (op == bc::opcode::emit_end) {
      if (open_blocks_.empty()) return;
      auto block = std::move(open_blocks_.back());
      open_blocks_.pop_back();
      if (block.syntax == block_syntax_kind::condition ||
          block.syntax == block_syntax_kind::at_condition) {
        --indent_;
        emit("}");
        return;
      }
      if (block.syntax == block_syntax_kind::section) {
        cur_root_ = block.call_root;  // ディスパッチはラムダの外側スコープに出力される
        /** セクション {{else}} ラムダは「else 内で制御移動したか」を bool で返す */
        if (block.phase == block_phase::else_body) emit("return false;");
        --indent_;
        emit("};");
        emit_section_dispatch(block, bc);
        if (block.phase == block_phase::main) --scope_depth_;
        return;
      }
      if (block.syntax == block_syntax_kind::inverted) {
        auto const needs = section_needs_for(block.inst);
        cur_root_ = block.call_root;
        --indent_;
        emit("};");
        auto body = "_body" + std::to_string(block.seq);
        auto body_call = body + "(" + block.parent_control;
        if (block.root_param) body_call += ", " + block.call_root;
        body_call += ")";
        auto els = block.else_seq ? "_else" + std::to_string(block.else_seq) : std::string{};
        auto els_call = block.else_seq ? (els + "(" + block.parent_control +
                         (block.else_root_param ? (", " + block.call_root) : "") + ")") : std::string{};
        /** VM do_inverted: loop.* special（未解決）は value→root の
         *  フィールド走査で実在すれば value_empty、無ければ empty=true（本体実行）。
         *  loop.parent.* 既知メタ（is_first 等）は「親ループが実在するときだけ」
         *  親ループ文脈の真偽の逆で本体実行し、親が無ければフィールド走査へフォールバック。 */
        auto const& inv_ref = bc.var_refs[block.inst->operand2];
        auto const inv_meta = classify_loop_parent_meta(inv_ref);
        auto const inv_parent_ctx = parent_loop_context_expr();
        bool const inv_meta_hook = !inv_ref.is_explicit_root && inv_ref.is_loop_parent &&
                                   inv_meta != loop_parent_meta_kind::none &&
                                   inv_meta != loop_parent_meta_kind::unknown &&
                                   inv_parent_ctx != "codegen_loop_context{}";
        /** .size 逆セクション（{{^items.size}}）: サイズが 0 のとき本体を 1 回実行（VM do_inverted と同一） */
        if (inv_ref.is_size_ref) {
          std::string empty_cond;
          if (!inv_ref.is_explicit_root &&
              (inv_ref.is_loop_parent || injamm::detail::classify_special_var(inv_ref.key) != injamm::detail::special_var_kind::none)) {
            empty_cond = cgns_name() + "::cg_loop_opt_size_" + hex_encode(inv_ref.key) + "(" + block.call_value + ", " + block.call_root + ").value_or(0) == 0";
          } else {
            empty_cond = "value_size(" + block.access + ") == 0";
          }
          emit("if (" + empty_cond + ") {");
          ++indent_;
          emit(body_call + ";");
          if (needs.failed) emit_error_propagate(block.parent_control);
          --indent_;
          if (block.else_seq) {
            emit("} else {");
            ++indent_;
            emit(els_call + ";");
            if (needs.failed) emit_error_propagate(block.parent_control);
            --indent_;
            emit("}");
          } else {
            emit("}");
          }
          return;
        }
        if (inv_meta_hook) {
          emit("if (" + inv_parent_ctx + ".active) {");
          ++indent_;
          emit("if (!(" + resolve_if_access(inv_ref) + ")) {");
          ++indent_;
          emit(body_call + ";");
          if (needs.failed) emit_error_propagate(block.parent_control);
          --indent_;
          if (block.else_seq) {
            emit("} else {");
            ++indent_;
            emit(els_call + ";");
            if (needs.failed) emit_error_propagate(block.parent_control);
            --indent_;
          }
          emit("}");
          --indent_;
          emit("} else {");
          ++indent_;
        }
        if (inv_meta_hook || (!inv_ref.is_explicit_root && (is_loop_unknown_ref(inv_ref) || inv_ref.is_loop_parent))) {
          auto const lf = "_lf" + std::to_string(block.seq);
          auto const found = "_lf_found" + std::to_string(block.seq);
          auto const emptyv = "_lf_empty" + std::to_string(block.seq);
          emit("bool " + found + " = false;");
          emit("bool " + emptyv + " = true;");
          emit(cgns_name() + "::cg_loop_get_" + hex_encode(inv_ref.key) + "(" + block.call_value + ", " +
               block.call_root + ", [&](const auto& " + lf + ") { " + found + " = true; " + emptyv +
               " = value_empty(" + lf + "); }, []() {});");
          emit("if (!" + found + " || " + emptyv + ") {");
          ++indent_;
          emit(body_call + ";");
          if (needs.failed) emit_error_propagate(block.parent_control);
          --indent_;
          if (block.else_seq) {
            emit("} else {");
            ++indent_;
            emit(els_call + ";");
            if (needs.failed) emit_error_propagate(block.parent_control);
            --indent_;
            emit("}");
          } else {
            emit("}");
          }
        } else if (!block.else_seq) {
          emit("if (value_empty(" + block.access + ")) {");
          ++indent_;
          emit(body_call + ";");
          if (needs.failed) emit_error_propagate(block.parent_control);
          --indent_;
          emit("}");
        } else {
          emit("if (value_empty(" + block.access + ")) {");
          ++indent_;
          emit(body_call + ";");
          if (needs.failed) emit_error_propagate(block.parent_control);
          --indent_;
          emit("} else {");
          ++indent_;
          emit(els_call + ";");
          if (needs.failed) emit_error_propagate(block.parent_control);
          --indent_;
          emit("}");
        }
        if (inv_meta_hook) {
          --indent_;
          emit("}");
        }
      }
    }
    else if (op == bc::opcode::emit_inverted) {
      /** 逆セクション: 本体をラムダに 1 回だけ書き、emit_end で value_empty 分岐を
       *  出す（セクションと同じ構造）。{{else}} は emit_else で else ラムダにする。
       *  アクセスが値スコープ相対の場合は二段解決ヘルパ経由（文なので安全）。 */
      auto const& ref = bc.var_refs[inst.operand2];
      auto access = resolve_value_access(ref);
      auto const call_value = value_expr();
      auto seq = ++lambda_seq_;
      bool rpm = root_param_inv_.count(&inst) != 0;
      std::string call_root = root_for_emit();
      auto const& ownership = control_ownership_.at(&inst);
      std::string params = "([[maybe_unused]] " + cgns_name() + "::control_slot& " + ownership.local_channel;
      if (rpm) {
        params += ", [[maybe_unused]] const auto& _rt" + std::to_string(seq);
        cur_root_ = "_rt" + std::to_string(seq);
      }
      emit("auto _body" + std::to_string(seq) + " = [&]" + params + ") {");
      ++indent_;
      open_block blk{
        .syntax = block_syntax_kind::inverted,
        .control_id = ownership.id,
        .local_control = ownership.local_channel,
        .parent_control = active_control_channel(),
        .access = access,
        .idx = scope_depth_,
        .seq = seq,
        .root_param = rpm,
        .call_root = call_root,
        .call_value = call_value,
        .inst = &inst,
      };
      open_blocks_.push_back(std::move(blk));
    }
    else if (op == bc::opcode::emit_at_index) {
      auto const loop = loop_context_expr();
      emit("if (" + loop + ".active) append_number(out, " + loop + ".index);");
    }
    else if (op == bc::opcode::emit_at_index1) {
      auto const loop = loop_context_expr();
      emit("if (" + loop + ".active) append_number(out, " + loop + ".index + 1);");
    }
    else if (op == bc::opcode::emit_at_first) {
      auto const loop = loop_context_expr();
      auto const cond = "(" + loop + ".active && " + loop + ".index == 0)";
      emit("if (" + cond + ") out.append(\"true\", 4u); else out.append(\"false\", 5u);");
    }
    else if (op == bc::opcode::emit_at_last) {
      auto const loop = loop_context_expr();
      auto const cond = "(" + loop + ".active && " + loop + ".index + 1 == " + loop + ".size)";
      emit("if (" + cond + ") out.append(\"true\", 4u); else out.append(\"false\", 5u);");
    }
    else if (op == bc::opcode::emit_at_size) {
      auto const loop = loop_context_expr();
      emit("if (" + loop + ".active) append_number(out, " + loop + ".size);");
    }
    else if (op == bc::opcode::emit_if) {
      auto access = resolve_if_access(bc.var_refs[inst.operand2]);
      emit("if (" + cgns_name() + "::cg_truthy(" + access + ")) {");
      ++indent_;
      auto const& ownership = control_ownership_.at(&inst);
      open_blocks_.push_back({
        .syntax = block_syntax_kind::condition,
        .control_id = ownership.id,
      });
    }
    else if (op == bc::opcode::emit_if_eq || op == bc::opcode::emit_if_ne ||
             op == bc::opcode::emit_if_gt || op == bc::opcode::emit_if_gte ||
             op == bc::opcode::emit_if_lt || op == bc::opcode::emit_if_lte) {
      auto const& ref = bc.var_refs[inst.operand2];
      auto const lhs = resolve_compare_lhs(ref);
      auto const rhs = get_compare_rhs_expression(ref);
      auto const rhs_kind = compare_rhs_kind_expression(ref);
      auto const guard = comparison_guard_full(ref);
      emit("if (" + guard + "codegen_compare(" + compare_opcode_expression(op) + ", " +
           rhs_kind + ", " + lhs + ", " + rhs + ")) {");
      ++indent_;
      auto const& ownership = control_ownership_.at(&inst);
      open_blocks_.push_back({
        .syntax = block_syntax_kind::condition,
        .control_id = ownership.id,
      });
    }
    else if (op == bc::opcode::emit_else) {
      if (!open_blocks_.empty() && open_blocks_.back().syntax == block_syntax_kind::section) {
        auto& blk = open_blocks_.back();
        if (blk.root_param) cur_root_ = blk.call_root;
        --indent_;
        emit("};");
        --scope_depth_;
        blk.else_seq = ++lambda_seq_;
        blk.phase = block_phase::else_body;
        blk.else_root_param = blk.inst && root_param_else_.count(blk.inst) != 0;
        blk.local_control = "_control_else" + std::to_string(blk.control_id);
        std::string params = "([[maybe_unused]] " + cgns_name() + "::control_slot& " + blk.local_control;
        if (blk.else_root_param) {
          cur_root_ = "_rt" + std::to_string(blk.else_seq);
          params += ", [[maybe_unused]] const auto& _rt" + std::to_string(blk.else_seq);
        }
        emit("auto _else" + std::to_string(blk.else_seq) + " = [&]" + params + ") -> bool {");
        ++indent_;
      } else if (!open_blocks_.empty() && open_blocks_.back().syntax == block_syntax_kind::inverted) {
        auto& blk = open_blocks_.back();
        if (blk.root_param) cur_root_ = blk.call_root;
        --indent_;
        emit("};");
        blk.else_seq = ++lambda_seq_;
        blk.phase = block_phase::else_body;
        blk.else_root_param = blk.root_param;
        blk.local_control = "_control_else" + std::to_string(blk.control_id);
        std::string params = "([[maybe_unused]] " + cgns_name() + "::control_slot& " + blk.local_control;
        if (blk.root_param) {
          cur_root_ = "_rt" + std::to_string(blk.else_seq);
          params += ", [[maybe_unused]] const auto& _rt" + std::to_string(blk.else_seq);
        }
        emit("auto _else" + std::to_string(blk.else_seq) + " = [&]" + params + ") {");
        ++indent_;
      } else {
        --indent_;
        emit("} else {");
        ++indent_;
        if (!open_blocks_.empty()) open_blocks_.back().phase = block_phase::else_body;
      }
    }
    else if (op == bc::opcode::emit_endif) {
      if (!open_blocks_.empty() &&
          (open_blocks_.back().syntax == block_syntax_kind::condition ||
           open_blocks_.back().syntax == block_syntax_kind::at_condition)) {
        open_blocks_.pop_back();
      }
      --indent_;
      emit("}");
    }
    else if (op == bc::opcode::emit_litvar) {
      emit("out.append(" + cpp_string(bc.literals[inst.operand]) + ", " + std::to_string(bc.literals[inst.operand].size()) + "u);");
      auto const& ref = bc.var_refs[inst.operand2];
      if (!emit_loop_parent_value(ref, false)) {
        emit_value_ref("html_escape_append_value(out, ", ");", ref);
      }
    }
    else if (op == bc::opcode::emit_litvar_raw) {
      emit("out.append(" + cpp_string(bc.literals[inst.operand]) + ", " + std::to_string(bc.literals[inst.operand].size()) + "u);");
      auto const& ref = bc.var_refs[inst.operand2];
      if (!emit_loop_parent_value(ref, true)) {
        emit_value_ref("append_value(out, ", ");", ref);
      }
    }
    else if (op == bc::opcode::emit_at_root) {
      emit("codegen_emit_root_value(out, " + root_expr() + ");");
    }
    else if (op == bc::opcode::emit_at_root_field) {
      auto const& key  = bc.var_refs[inst.operand].key;
      auto const  expr = field_path_expr(root_expr(), key);
      if (key.size() > 5 && key.rfind(".size") == key.size() - 5) {
        emit("if constexpr (" + cgns_name() + "::cg_has_path_" + hex_encode(key) +
             "<std::remove_cvref_t<decltype(" + root_expr() + ")>>()) {");
        ++indent_;
        emit("html_escape_append_value(out, " + expr + ");");
        --indent_;
        emit("}");
      } else {
        emit("html_escape_append_value(out, " + expr + ");");
      }
    }
    else if (op == bc::opcode::emit_at_root_field_raw) {
      auto const& key  = bc.var_refs[inst.operand].key;
      auto const  expr = field_path_expr(root_expr(), key);
      if (key.size() > 5 && key.rfind(".size") == key.size() - 5) {
        emit("if constexpr (" + cgns_name() + "::cg_has_path_" + hex_encode(key) +
             "<std::remove_cvref_t<decltype(" + root_expr() + ")>>()) {");
        ++indent_;
        emit("append_value(out, " + expr + ");");
        --indent_;
        emit("}");
      } else {
        emit("append_value(out, " + expr + ");");
      }
    }
    else if (op == bc::opcode::emit_at_key) {
      emit("out.append(_key" + std::to_string(scope_depth_) + ");");
    }
    else if (op == bc::opcode::emit_this) {
      auto const fn   = (inst.operand != 0) ? std::string{"append_value(out, "} : std::string{"html_escape_append_value(out, "};
      auto const expr = (scope_depth_ > 0) ? ("_item" + std::to_string(scope_depth_)) : value_expr();
      emit(fn + expr + ");");
    }
    else if (op == bc::opcode::emit_filtered) {
      emit("html_escape_append(out, _filtered);");
    }
    else if (op == bc::opcode::emit_filtered_raw) {
      emit("out.append(_filtered);");
    }
    else if (op == bc::opcode::resolve_filtered) {
      auto const& ref = bc.var_refs[inst.operand2];
      bool use_json = (ref.filter_flags & 1) != 0;
      cur_filter_ref_ = &ref;
      filter_str_pos_ = 0;
      // format フィルタは型付き値に適用する（VM の do_resolve_filtered と同様）
      bool use_format = (ref.filter_flags & 2) != 0;
      std::string fmt_str;
      if (use_format) {
        for (auto const& f : ref.filters) {
          if (f.filter == static_cast<std::uint8_t>(injamm::detail::string_filter::format)) { fmt_str = f.str_arg1; break; }
        }
      }
      /** _filtered への値ロード本体（access 式を差し替えて再利用する。Glaze 有無両対応） */
      auto emit_resolve_load = [&](std::string const& acc, bool inside_expected_lambda = false) {
        if (use_json) {
          emit("codegen_load_filtered_json(_filtered, " + acc + ");");
        } else if (use_format) {
          auto const res = "_fmt_res" + std::to_string(++lambda_seq_);
          emit("auto " + res + " = codegen_load_filtered_formatted(_filtered, " + acc + ", " + cpp_string(fmt_str) + ");");
          emit_expected_check(res, inside_expected_lambda);
        } else {
          emit("codegen_load_filtered(_filtered, " + acc + ");");
        }
      };
      /** 文字列リテラルキー（{{ "abc" | format("<5") }}）: 値解決せずリテラル自体を _filtered にロードする */
      if (!ref.is_size_ref) {
        if (auto const literal = injamm::detail::parse_string_literal(ref.key)) {
          emit_resolve_load("std::string_view(" + cpp_string(*literal) + ", " + std::to_string(literal->size()) + ")");
          return;
        }
      }
      auto const special_kind = injamm::detail::classify_special_var(ref.key);
      if (!ref.is_explicit_root && special_kind != injamm::detail::special_var_kind::none &&
          std::string_view{ref.key}.starts_with("loop.")) {
        if (auto meta = resolve_loop_meta_ref(ref)) {
          auto const stat = "_lf_stat" + std::to_string(++lambda_seq_);
          emit("auto " + stat + " = [&]() -> std::expected<void, injamm::error_ctx> {");
          ++indent_;
          emit("if (" + meta->loop + ".active) {");
          ++indent_;
          emit_resolve_load(meta->value, true);
          emit("return {};");
          --indent_;
          emit("}");
          emit("return " + cgns_name() + "::cg_loop_get_" + hex_encode(ref.key) + "(" + value_expr() + ", " + value_expr() +
               ", [&](const auto& _lv) -> std::expected<void, injamm::error_ctx> {");
          ++indent_;
          emit_resolve_load("_lv", true);
          emit("return {};");
          --indent_;
          emit("}, [&]() -> std::expected<void, injamm::error_ctx> {");
          ++indent_;
          emit("return std::unexpected(injamm::error_ctx{.ec = injamm::error_code::unknown_key});");
          --indent_;
          emit("});");
          --indent_;
          emit("}();");
          emit("if (!" + stat + ") " + error_return_statement(stat));
          return;
        }
      }
      auto access = resolve_value_access(ref);
      if (!ref.is_explicit_root && special_kind != injamm::detail::special_var_kind::none &&
          std::string_view{ref.key}.starts_with("loop.")) {
        /** VM do_resolve_filtered と同一の value → root フィールド走査（unknown loop.* は
         *  実在フィールドとしても解決）。未解決なら unknown_key エラー。
         *  ループ本体（void ラムダ）内では既存の partial と同じ規約でエラーを報告できないため
         *  チャネルに記録して打ち切る。 */
        auto const stat = "_lf_stat" + std::to_string(++lambda_seq_);
        emit("auto " + stat + " = " + cgns_name() + "::cg_loop_get_" + hex_encode(ref.key) + "(" +
             value_expr() + ", " + root_expr() +
             ", [&](const auto& _lv) -> std::expected<void, injamm::error_ctx> {");
        ++indent_;
        if (ref.is_size_ref) {
          emit("_filtered.clear(); append_number(_filtered, value_size(_lv));");
        } else {
          emit_resolve_load("_lv", true);
        }
        emit("return {};");
        --indent_;
        emit("}, [&]() -> std::expected<void, injamm::error_ctx> {");
        ++indent_;
        emit("return std::unexpected(injamm::error_ctx{.ec = injamm::error_code::unknown_key});");
        --indent_;
        emit("});");
        emit("if (!" + stat + ") " + error_return_statement(stat));
        return;
      }
      /** {{field.size | filter}}: base のサイズを _filtered に載せる（VM do_resolve_filtered と同一）。
       *  v7 からは .size が is_size_ref（key = base）へ正規化されるためフラグで判定する */
      if (ref.is_size_ref) {
        emit("_filtered.clear(); append_number(_filtered, value_size(" + resolve_value_access(ref) + "));");
        return;
      }
      emit_resolve_load(access);
    }
    else if (op == bc::opcode::filter_string) {
      // 汎用文字列フィルタ。文字列引数は VM と同様 var_ref.filters から読む
      // （operand3 は substr の arg2 を除き未使用）。
      auto const kind = static_cast<injamm::detail::string_filter>(inst.operand2);
      auto const arg = std::to_string(static_cast<std::int32_t>(inst.operand));
      std::string lit1, lit2;
      if (cur_filter_ref_ && filter_str_pos_ < cur_filter_ref_->filters.size()) {
        auto const& fe = cur_filter_ref_->filters[filter_str_pos_++];
        lit1 = cpp_string(fe.str_arg1);
        lit2 = cpp_string(fe.str_arg2);
      } else {
        ++filter_str_pos_;
      }
      switch (kind) {
      case injamm::detail::string_filter::upper:      emit("filter_to_upper(_filtered);"); break;
      case injamm::detail::string_filter::lower:      emit("filter_to_lower(_filtered);"); break;
      case injamm::detail::string_filter::capitalize: emit("filter_capitalize(_filtered);"); break;
      case injamm::detail::string_filter::title:      emit("filter_title(_filtered);"); break;
      case injamm::detail::string_filter::trim:       emit("filter_trim(_filtered, " + (lit1.empty() ? "\"\"" : lit1) + ");"); break;
      case injamm::detail::string_filter::ltrim:      emit("filter_ltrim(_filtered, " + (lit1.empty() ? "\"\"" : lit1) + ");"); break;
      case injamm::detail::string_filter::rtrim:      emit("filter_rtrim(_filtered, " + (lit1.empty() ? "\"\"" : lit1) + ");"); break;
      case injamm::detail::string_filter::left:       emit("filter_left(_filtered, " + arg + ");"); break;
      case injamm::detail::string_filter::right:      emit("filter_right(_filtered, " + arg + ");"); break;
      case injamm::detail::string_filter::center:     emit("filter_center(_filtered, " + arg + ");"); break;
      case injamm::detail::string_filter::truncate:   emit("filter_truncate(_filtered, " + arg + ");"); break;
      case injamm::detail::string_filter::substr:     emit("filter_substr(_filtered, " + arg + ", " + std::to_string(static_cast<std::int32_t>(inst.operand3)) + ");"); break;
      case injamm::detail::string_filter::replace:    emit("filter_replace(_filtered, " + (lit1.empty() ? "\"\"" : lit1) + ", " + (lit2.empty() ? "\"\"" : lit2) + ");"); break;
      case injamm::detail::string_filter::default_value: emit("filter_default(_filtered, " + (lit1.empty() ? "\"\"" : lit1) + ");"); break;
      case injamm::detail::string_filter::to_json:    break; // resolve_filtered で処理済み
      case injamm::detail::string_filter::safe:       break; // safe: no-op
      case injamm::detail::string_filter::indent:     emit("filter_indent(_filtered, " + arg + ");"); break;
      case injamm::detail::string_filter::pad:        emit("filter_pad(_filtered, " + arg + ", " + (lit1.empty() ? "\" \"" : lit1) + ");"); break;
      case injamm::detail::string_filter::pluralize:  emit("filter_pluralize(_filtered, " + (lit1.empty() ? "\"\"" : lit1) + ", " + (lit2.empty() ? "\"\"" : lit2) + ");"); break;
      case injamm::detail::string_filter::format:     emit("filter_format(_filtered);"); break;
      case injamm::detail::string_filter::repeat:     emit("filter_repeat(_filtered, " + arg + ");"); break;
      case injamm::detail::string_filter::urlencode:  emit("filter_urlencode(_filtered);"); break;
      case injamm::detail::string_filter::trim_left:
        emit("filter_trim_left(_filtered, " + arg + ", " + (lit1.empty() ? "\"\"" : lit1) + ");");
        break;
      case injamm::detail::string_filter::numify_precision:
        emit("filter_numify_precision(_filtered, " + arg + ");");
        break;
      }
    }
    else if (op == bc::opcode::filter_int) {
      // 汎用整数フィルタ: operand2 = int_filter 種別, operand = arg
      auto const kind = static_cast<injamm::detail::int_filter>(inst.operand2);
      auto const arg = std::to_string(static_cast<std::int32_t>(inst.operand));
      switch (kind) {
      case injamm::detail::int_filter::abs:     emit("filter_int_abs(_filtered);"); break;
      case injamm::detail::int_filter::hex:     emit("filter_int_hex(_filtered);"); break;
      case injamm::detail::int_filter::oct:     emit("filter_int_oct(_filtered);"); break;
      case injamm::detail::int_filter::bin:     emit("filter_int_bin(_filtered);"); break;
      case injamm::detail::int_filter::neg:     emit("filter_int_neg(_filtered);"); break;
      case injamm::detail::int_filter::mod: {
        auto const res = "_filt_res" + std::to_string(++lambda_seq_);
        emit("auto " + res + " = filter_int_mod(_filtered, " + arg + ");");
        emit_expected_check(res);
        break;
      }
      case injamm::detail::int_filter::numify:  emit("filter_int_numify(_filtered);"); break;
      case injamm::detail::int_filter::is_neg:  emit("filter_int_is_neg(_filtered);"); break;
      case injamm::detail::int_filter::eq:      emit("filter_int_eq(_filtered, " + arg + ");"); break;
      case injamm::detail::int_filter::ne:      emit("filter_int_ne(_filtered, " + arg + ");"); break;
      case injamm::detail::int_filter::gt:      emit("filter_int_gt(_filtered, " + arg + ");"); break;
      case injamm::detail::int_filter::gte:     emit("filter_int_gte(_filtered, " + arg + ");"); break;
      case injamm::detail::int_filter::lt:      emit("filter_int_lt(_filtered, " + arg + ");"); break;
      case injamm::detail::int_filter::lte:     emit("filter_int_lte(_filtered, " + arg + ");"); break;
      case injamm::detail::int_filter::zerofill: emit("filter_int_zerofill(_filtered, " + arg + ");"); break;
      case injamm::detail::int_filter::add:     emit("filter_int_add(_filtered, " + arg + ");"); break;
      case injamm::detail::int_filter::sub:     emit("filter_int_sub(_filtered, " + arg + ");"); break;
      case injamm::detail::int_filter::mul:     emit("filter_int_mul(_filtered, " + arg + ");"); break;
      case injamm::detail::int_filter::div: {
        auto const res = "_filt_res" + std::to_string(++lambda_seq_);
        emit("auto " + res + " = filter_int_div(_filtered, " + arg + ");");
        emit_expected_check(res);
        break;
      }
      }
    }
    else if (op == bc::opcode::filter_float) {
      auto const kind = static_cast<injamm::detail::float_filter>(inst.operand2);
      switch (kind) {
        case injamm::detail::float_filter::precision:
          emit("filter_float_precision(_filtered, " + std::to_string(static_cast<std::int32_t>(inst.operand)) + ");");
          break;
        case injamm::detail::float_filter::round:
          emit("filter_float_round(_filtered, " + std::to_string(inst.operand) + ");");
          break;
      }
    }
    else if (op == bc::opcode::emit_if_filtered) {
      // VM (bytecode_exec.hpp handle_emit_if_filtered) と同じ真偽判定（operand3 は否定フラグ）
      if (inst.operand3 != 0)
        emit("if (_filtered.empty() || _filtered == \"false\" || _filtered == \"0\") {");
      else
        emit("if (!_filtered.empty() && _filtered != \"false\" && _filtered != \"0\") {");
      ++indent_;
      auto const& ownership = control_ownership_.at(&inst);
      open_blocks_.push_back({.syntax = block_syntax_kind::condition, .control_id = ownership.id});
    }
    else if (op == bc::opcode::emit_if_or || op == bc::opcode::emit_if_and) {
      auto lhs = resolve_if_access(bc.var_refs[inst.operand2]);
      auto rhs = resolve_if_access(bc.var_refs[inst.operand3]);
      emit("if (" + cgns_name() + "::cg_truthy(" + lhs + ") " + (op == bc::opcode::emit_if_or ? "||" : "&&") + " " + cgns_name() + "::cg_truthy(" + rhs + ")) {");
      ++indent_;
      auto const& ownership = control_ownership_.at(&inst);
      open_blocks_.push_back({.syntax = block_syntax_kind::condition, .control_id = ownership.id});
    }
    else if (op == bc::opcode::emit_if_not) {
      auto access = resolve_if_access(bc.var_refs[inst.operand2]);
      emit("if (!" + cgns_name() + "::cg_truthy(" + access + ")) {");
      ++indent_;
      auto const& ownership = control_ownership_.at(&inst);
      open_blocks_.push_back({.syntax = block_syntax_kind::condition, .control_id = ownership.id});
    }
    else if (op == bc::opcode::call_partial) {
      /* partial 呼び出し: emit_partial_dispatch で生成された render_partial_impl に
         現在値とルートを渡す（VM handle_call_partial と同一）。
         partial 本体は値 → ルートの二段解決で生成されているため、ループ内から呼んだ
         グローバル partial も現在の要素を優先して解決される（従来はルート固定で
         VM と結果が不一致だった）。local partial も同じ経路で描画される。 */
      auto const target_id = partial_target_id(bc, inst.operand);
      if (target_id != no_partial_target()) {
        auto const call_expr = partial_impl_name() + "<" + std::to_string(target_id) + "u>(" +
                               value_expr() + ", " + root_expr() + ", " + loop_context_expr() + ", " +
                               parent_loop_context_expr() + ", " +
                               active_control_channel() + ", out)";
        if (!partial_body_may_fail(target_id)) {
          /** 参照先 partial 本体がエラーを返し得ない場合は expected チェックを省略 */
          emit("(void)" + call_expr + ";");
        } else {
          auto const result = "_partial_result" + std::to_string(++lambda_seq_);
          emit("auto " + result + " = " + call_expr + ";");
          /* 生成済み partial のエラーは制御移動に変換せず、チャネル経由でルートまで伝播する
             （セクション {{else}} ラムダは bool（制御移動通知）しか返せないため、
             そこではエラーをチャネルに記録して制御移動として報告する）。 */
          if (in_control_lambda() || in_else_body_lambda()) {
            auto const ch = active_control_channel();
            emit("if (!" + result + ") { " + ch + ".failed = true; " + ch + ".error = " + result +
                 ".error(); " + control_return_statement() + " }");
          } else {
            emit("if (!" + result + ") return std::unexpected(" + result + ".error());");
          }
        }
      }
    }
    else if (op == bc::opcode::emit_var_size) {
      auto const& ref = bc.var_refs[inst.operand];
      if (!ref.is_explicit_root &&
          (injamm::detail::classify_special_var(ref.key) != injamm::detail::special_var_kind::none ||
           classify_loop_parent_meta(ref) != loop_parent_meta_kind::none)) {
        /** VM handle_emit_var_size は loop.* / loop.parent.* special をメタデータ解決せず
         *  値側 → ルート側のフィールド走査のみを行い、未解決なら unknown_key を返す */
        emit_loop_unknown_size(ref);
      } else {
        emit_value_ref("append_number(out, value_size(", "));", ref);
      }
    }
    else if (op == bc::opcode::emit_break) {
      emit(active_control_channel() + ".break_requested = true;");
      emit(control_return_statement());
    }
    else if (op == bc::opcode::emit_continue) {
      emit(active_control_channel() + ".continue_requested = true;");
      emit(control_return_statement());
    }
    else if (op == bc::opcode::halt) {
      // 何もしない
    }
    else {
      emit("// TODO: opcode " + std::to_string(static_cast<int>(op)));
    }
  }

  /** @brief 命令列をリテラル結合・litvar 融合付きで出力する */
  void emit_instruction_sequence(bc::bytecode const& bc) {
    std::string accumulated_literals;
    auto        flush_literals = [&]() {
      if (!accumulated_literals.empty()) {
        /** NUL を含むリテラルも切断されないよう明示バイト長で append する */
        emit("out.append(" + cpp_string(accumulated_literals) + ", " + std::to_string(accumulated_literals.size()) + "u);");
        accumulated_literals.clear();
      }
    };

    for (std::size_t ii = 0; ii < bc.instructions.size(); ++ii) {
      auto const& inst = bc.instructions[ii];
      auto        op   = inst.op;
      if (op == bc::opcode::emit_literal) {
        accumulated_literals += bc.literals[inst.operand];
        continue;
      }
      if (op == bc::opcode::emit_litvar) {
        accumulated_literals += bc.literals[inst.operand];
        flush_literals();
        auto const& ref = bc.var_refs[inst.operand2];
        if (!emit_loop_parent_value(ref, false)) {
          emit_value_ref("html_escape_append_value(out, ", ");", ref);
        }
        continue;
      }
      if (op == bc::opcode::emit_litvar_raw) {
        accumulated_literals += bc.literals[inst.operand];
        flush_literals();
        auto const& ref = bc.var_refs[inst.operand2];
        if (!emit_loop_parent_value(ref, true)) {
          emit_value_ref("append_value(out, ", ");", ref);
        }
        continue;
      }
      flush_literals();
      if (try_emit_fused_cased_filter(ii, bc)) {
        ii += 2;
        continue;
      }
      emit_instruction(inst, bc);
    }
    flush_literals();
  }

public:
  /**
   * @brief コンストラクタ
   * @param type_name データ型名（コメント用）
   * @param ns 生成コードの名前空間
   * @param func_prefix 関数名プレフィックス（デフォルト: 空 = "render"）
   */
  code_generator(std::string type_name, std::string ns, std::string func_prefix = "", bool no_simd = false)
    : type_name_(std::move(type_name)), namespace_(std::move(ns)), func_prefix_(std::move(func_prefix)), no_simd_(no_simd) {}

  /** @brief generate() が対応不能な命令を検出した場合の説明（成功時は空文字列） */
  [[nodiscard]] std::string const& unsupported_feature() const noexcept { return unsupported_feature_; }

  /**
   * @brief codegen が対応していない命令がバイトコードに含まれるか検出する
   * @return 対応不能な命令の名前。すべて対応可能なら空文字列
   */
  static std::string find_unsupported(bc::bytecode const& bc) {
    std::function<std::string(bc::bytecode const&)> scan = [&](bc::bytecode const& b) -> std::string {
      for (auto const& inst : b.instructions) {
        if (inst.op == bc::opcode::emit_at_key) {
          /** {{loop.key}}（マップ反復キー）: 生成コードに _keyN 変数の宣言が存在しないため
           *  コンパイル不能なヘッダになる。 */
          return "{{loop.key}} (map iteration key)";
        }
      }
      for (auto const& ref : b.var_refs) {
        /** {{@key}} 等の @ 変数: emit_var 経由で "data.@key" という不正なメンバアクセスに
         *  なるため拒否する（旧実装はコンパイル不能なヘッダを書き出したまま exit 0 だった）。 */
        if (!ref.key.empty() && ref.key[0] == '@') {
          return "{{" + ref.key + "}} (@ 変数は codegen 未対応)";
        }
        /** AOT のメンバーアクセス式（data.<key> / v.<key>）へ直接展開される参照キーは
         *  純粋な C++ 識別子ドットパス（ident(.ident)*、単独 this 除く）のみ許可する。
         *  配列添字（guests.0）や任意の C++ トークンを含むキーの識別子注入を防ぐ。 */
        bool const literal_key = injamm::detail::parse_string_literal(ref.key).has_value();
        if (literal_key) {
          if ((ref.filters.empty() && ref.int_filters.empty() && ref.float_filters.empty()) || ref.is_explicit_root ||
              ref.binding_first || ref.is_size_ref || ref.is_loop_parent || ref.section_op_count != 0) {
            return "{{" + ref.key + "}} (不正な文字列リテラル参照)";
          }
        } else if (!injamm::detail::is_valid_cpp_dotted_path(ref.key, /*allow_this=*/true)) {
          return "{{" + ref.key + "}} (不正な C++ 識別子・ドットパス)";
        }
        /** {{loop.key}} / {{loop.parent.key}}: map 反復キーがループ文脈に存在しないため
         *  codegen 未対応。emit 以外（if / 比較など）でも VM と結果が一致しないため
         *  全命令種別で拒否する（明示 root.loop.key は実フィールド参照のため除外）。 */
        if (!ref.is_explicit_root) {
          auto const key_special = injamm::detail::classify_special_var(ref.key);
          if (key_special == injamm::detail::special_var_kind::loop_key ||
              key_special == injamm::detail::special_var_kind::lp_key) {
            return "{{" + ref.key + "}} (map iteration key)";
          }
        }
        auto const rhs_kind = static_cast<injamm::detail::compare_operand_kind>(ref.compare_rhs_kind);
        /** 比較の右辺が変数/フィールド参照の場合は純粋な C++ 識別子ドットパスであることを検証し、
         *  loop キー参照も拒否する（二防御: ローダー未経由の構築でも注入を許さない） */
        if (rhs_kind == injamm::detail::compare_operand_kind::variable ||
            rhs_kind == injamm::detail::compare_operand_kind::field) {
          if (!injamm::detail::is_valid_cpp_dotted_path(ref.compare_rhs_text, /*allow_this=*/false)) {
            return "{{" + ref.compare_rhs_text + "}} (比較 RHS が不正な C++ 識別子・ドットパス)";
          }
          if (!ref.compare_rhs_root) {
            auto const rhs_special = injamm::detail::classify_special_var(ref.compare_rhs_text);
            if (rhs_special == injamm::detail::special_var_kind::loop_key ||
                rhs_special == injamm::detail::special_var_kind::lp_key) {
              return "{{" + ref.compare_rhs_text + "}} (map iteration key)";
            }
          }
        } else if (rhs_kind == injamm::detail::compare_operand_kind::int64_literal) {
          if (!injamm::detail::is_valid_int64_literal_text(ref.compare_rhs_text)) {
            return "比較 RHS が不正な int64 リテラル";
          }
        } else if (rhs_kind == injamm::detail::compare_operand_kind::uint64_literal) {
          if (!injamm::detail::is_valid_u64_literal_text(ref.compare_rhs_text)) {
            return "比較 RHS が不正な uint64 リテラル";
          }
        }
      }
      for (auto const& pe : b.partial_entries) {
        if (!pe.bc) continue;
        auto nested = scan(*pe.bc);
        if (!nested.empty()) return nested;
      }
      return {};
    };
    return scan(bc);
  }

  /** @brief C++ 名前空間指定（単一識別子または `::` 区切りのネスト識別子、キーワード不可）を検証する */
  static bool is_valid_cpp_namespace(std::string_view ns) noexcept {
    if (ns.empty()) return false;
    std::size_t pos = 0;
    while (pos <= ns.size()) {
      auto const sep = ns.find("::", pos);
      auto const end = (sep == std::string_view::npos) ? ns.size() : sep;
      auto const seg = ns.substr(pos, end - pos);
      if (!injamm::detail::is_valid_cpp_ident(seg)) return false;
      if (sep == std::string_view::npos) break;
      pos = sep + 2;
      if (pos >= ns.size()) return false;
    }
    return true;
  }

  /**
   * @brief バイトコードから C++ コードを生成
   * @param bc 入力バイトコード
   * @return 生成された C++ ヘッダファイルの内容。対応不能な命令を含む場合は nullopt
   */
  std::optional<std::string> generate(bc::bytecode const& bc) {
    if (!is_valid_cpp_namespace(namespace_)) {
      unsupported_feature_ = "不正な名前空間名: " + namespace_;
      return std::nullopt;
    }
    if (!func_prefix_.empty() && !injamm::detail::is_valid_cpp_ident(func_prefix_)) {
      unsupported_feature_ = "不正な関数プレフィックス名: " + func_prefix_;
      return std::nullopt;
    }
    if (auto unsupported = find_unsupported(bc); !unsupported.empty()) {
      unsupported_feature_ = unsupported;
      return std::nullopt;
    }
    /** 二段解決ヘルパのキーを出力前に確定する（ヘルパは使用箇所より前に生成が必要） */
    effects_cache_.clear();
    effects_visiting_.clear();
    section_needs_.clear();
    two_stage_keys_.clear();
    loop_unknown_keys_.clear();
    field_segments_.clear();
    field_paths_.clear();
    binding_keys_.clear();
    metadata_index_loops_.clear();
    collect_two_stage_keys(bc, false, 0);
    // リテラルの合計サイズ + 補間値の推定サイズで reserve を過大見積もりする
    std::size_t total_literal_size = 0;
    for (auto const& lit : bc.literals) {
      total_literal_size += lit.size();
    }
    constexpr std::size_t interp_estimate = 32;   // 補間値1つあたりの推定バイト数
    // SSO 容量（libstdc++=15, MSVC=22 をカバーする最小値）。このサイズ以下の出力は
    // std::string の SSO でヒープ確保なしで収まるため、reserve 自体を省略できる。
    constexpr std::size_t sso_capacity = 15;
    std::size_t reserve_size = total_literal_size + count_interpolations(bc) * interp_estimate;
    // SSO に収まる見込みの小テンプレートは reserve を省略し、ヒープ確保を避ける。
    // 各補間値が最大 SSO 容量まで出力し得ると仮定しても全体が SSO に収まる場合のみ
    // 省略する（リテラルのみで 15 バイト以下、または補間1つのみでリテラルなし）。
    if (total_literal_size + count_interpolations(bc) * sso_capacity <= sso_capacity) {
      reserve_size = 0;
    }

    emit_header();
    /* partial ディスパッチ関数を先に出力: メイン関数と partial 本体から partial 本体ノード ID で
       呼び出し、公開 API render_partial<"name"> も同じディスパッチを使う。
       partial がない場合は何も出力しない。 */
    emit_partial_dispatch(bc);
    emit_render_into_start(reserve_size, uses_filtered(bc));

    /* range-for 化の判定をループ命令の生成前に済ませる */
    precompute_control_ownership(bc);
    precompute_index_loops(bc);
    precompute_section_needs(bc);

    emit_instruction_sequence(bc);

    emit_render_into_end();
    emit_render_wrapper_start();
    emit_footer();
    return out_.str();
  }
};

// ============================================================
// CLI
// ============================================================

/**
 * @brief テンプレート→バイトコード変換用ダミーコンテキスト
 *
 * @details injamm の engine はテンプレートコンパイル時に glaze リフレクションで
 *          フィールドインデックスを解決する。コードジェネレータはフィールド名による
 *          直接アクセスコードを生成するため、インデックス解決結果は不要である。
 *          このダミー型は engine の型引数を満たすためだけに存在し、解決された
 *          フィールドインデックスはバイトコードシリアライズ時に破棄される。
 */
namespace {

struct DummyCtx {
  int _dummy{};
};

} // namespace

template <>
struct glz::meta<DummyCtx> {
  static constexpr auto value = glz::object("_dummy", &DummyCtx::_dummy);
};

/** @brief ライブラリの bytecode をコードジェネレータ入力の bc::bytecode へ変換する。
 *  検証は load_bytecode 側で完了しているため、ここでは機械的なフィールド複製のみ行う。 */
bc::bytecode to_bc_bytecode(injamm::detail::bytecode const& src) {
  bc::bytecode out;
  out.is_simple          = src.is_simple;
  out.literal_total_size = src.literal_total_size;
  out.literals           = src.literals;
  out.instructions.reserve(src.instructions.size());
  for (auto const& inst : src.instructions) {
    out.instructions.push_back(bc::instruction{inst.op, inst.operand, inst.operand2, inst.operand3});
  }
  out.var_refs.reserve(src.var_refs.size());
  for (auto const& ref : src.var_refs) {
    bc::var_ref r;
    r.key                  = ref.key;
    r.has_dot              = ref.has_dot;
    r.is_loop_parent       = ref.is_loop_parent;
    r.root_fallback        = ref.root_fallback;
    r.compare_rhs_kind     = static_cast<std::uint8_t>(ref.compare_rhs_kind);
    r.compare_rhs_text     = ref.compare_rhs_text;
    r.compare_rhs_has_dot  = ref.compare_rhs_has_dot;
    r.compare_rhs_root     = ref.compare_rhs_root;
    r.compare_rhs_float    = ref.compare_rhs_float;
    r.filter_flags         = ref.filter_flags;
    r.is_size_ref          = ref.is_size_ref;
    r.binding_first        = ref.binding_first;
    r.is_explicit_root     = ref.is_explicit_root;
    r.section_op_count     = ref.section_op_count;
    for (std::uint8_t i = 0; i < ref.section_op_count; ++i) {
      r.section_ops[i].kind     = ref.section_ops[i].kind;
      r.section_ops[i].arg      = ref.section_ops[i].arg;
      r.section_ops[i].arg2     = ref.section_ops[i].arg2;
      r.section_ops[i].str_arg1 = ref.section_ops[i].str_arg1;
    }
    r.filters.reserve(ref.filters.size());
    for (auto const& f : ref.filters) {
      r.filters.push_back(bc::string_filter_entry{static_cast<std::uint8_t>(f.filter), f.arg1, f.arg2,
                                                  std::string{f.str_arg1}, std::string{f.str_arg2}});
    }
    r.int_filters.reserve(ref.int_filters.size());
    for (auto const& f : ref.int_filters) {
      r.int_filters.push_back(bc::int_filter_entry{static_cast<std::uint8_t>(f.filter), f.arg});
    }
    r.float_filters.reserve(ref.float_filters.size());
    for (auto const& f : ref.float_filters) {
      r.float_filters.push_back(bc::float_filter_entry{static_cast<std::uint8_t>(f.filter), f.arg});
    }
    out.var_refs.push_back(std::move(r));
  }
  out.partial_entries.reserve(src.partial_entries.size());
  for (auto const& pe : src.partial_entries) {
    bc::partial_entry e;
    e.name  = pe.name;
    e.local = pe.local;
    if (pe.bc) e.bc = std::make_unique<bc::bytecode>(to_bc_bytecode(*pe.bc));
    out.partial_entries.push_back(std::move(e));
  }
  return out;
}

/** @brief 使用方法を表示 */
void print_usage() {
  std::cerr << "用法: injamm_codegen (-i|--input <input.bc> | -e|--expr <template>) "
               "(-t|--type <Type>) (-o|--output <output.hpp>) [-n|--namespace <namespace>] "
               "[-p|--prefix <prefix>] [--no-simd]\n";
  std::cerr << "\nオプション:\n";
  std::cerr << "  -i, --input <file>     入力バイトコードファイル (.bc)\n";
  std::cerr << "  -e, --expr <string>    インラインテンプレート文字列\n";
  std::cerr << "  -t, --type <type>      データ型名 (例: UserData, myapp::UserInfo)\n";
  std::cerr << "  -o, --output <file>    出力ヘッダファイル (.hpp)\n";
  std::cerr << "  -n, --namespace <ns>   生成コードの名前空間 (デフォルト: generated)\n";
  std::cerr << "  -p, --prefix <prefix>  関数名プレフィックス (デフォルト: render)\n";
  std::cerr << "  --no-simd   SIMD命令を生成しない（デフォルト: 有効）\n";
  std::cerr << "  -h, --help  ヘルプ表示\n";
}

/**
 * @brief メインエントリポイント
 *
 * @details コマンド引数を解析し、テンプレート文字列またはバイトコードファイルから
 *          C++ レンダリング関数を生成する。-e が指定された場合は engine でテンプレートを
 *          コンパイル後、save_bytecode でバイナリシリアライズしてライブラリの
 *          load_bytecode に受け渡す。-i が指定された場合は .bc ファイルを
 *          load_bytecode<DummyCtx>（v7 専用・共通検証付き）で読み込む。
 *
 * @param argc 引数の個数
 * @param argv 引数の配列
 * @return int 正常終了時 0、エラー時 1
 */
int main(int argc, char* argv[]) {
  std::string input_path;   /**< .bc ファイルのパス（-i で指定） */
  std::string expr_tmpl;    /**< インラインテンプレート文字列（-e で指定） */
  std::string type_name;    /**< データ型名（-t で指定、例: UserData） */
  std::string output_path;  /**< 出力ヘッダファイルのパス（-o で指定） */
  std::string ns = "generated";   /**< 生成コードの名前空間（-n で指定、デフォルト: generated） */
  std::string prefix;       /**< 関数名プレフィックス（-p で指定、デフォルト: render） */
  bool no_simd = false;     /**< SIMD 最適化を無効化するフラグ（--no-simd で指定） */

  for (int i = 1; i < argc; ++i) {
    std::string_view arg = argv[i];
    if ((arg == "-i" || arg == "--input") && i + 1 < argc) { input_path = argv[++i]; }
    else if ((arg == "-e" || arg == "--expr" || arg == "--template") && i + 1 < argc) { expr_tmpl = argv[++i]; }
    else if ((arg == "-t" || arg == "--type") && i + 1 < argc) { type_name = argv[++i]; }
    else if ((arg == "-o" || arg == "--output") && i + 1 < argc) { output_path = argv[++i]; }
    else if ((arg == "-n" || arg == "--namespace") && i + 1 < argc) { ns = argv[++i]; }
    else if ((arg == "-p" || arg == "--prefix") && i + 1 < argc) { prefix = argv[++i]; }
    else if (arg == "--no-simd") { no_simd = true; }
    else if (arg == "-h" || arg == "--help") { print_usage(); return 0; }
    else { std::cerr << "不明なオプション: " << arg << "\n"; print_usage(); return 1; }
  }

  /* -e か -i のいずれか、および -t, -o は必須 */
  if ((input_path.empty() && expr_tmpl.empty()) || type_name.empty() || output_path.empty()) {
    std::cerr << "エラー: -e (または -i) と -t, -o は必須です\n";
    print_usage();
    return 1;
  }
  /* -n / -p の C++ 識別子検証（生成コードへの任意トークン注入を防ぐ） */
  if (!code_generator::is_valid_cpp_namespace(ns)) {
    std::cerr << "エラー: -n/--namespace は有効な C++ 名前空間名（非予約語識別子・:: 区切り可）である必要があります: " << ns << "\n";
    return 1;
  }
  if (!prefix.empty() && !injamm::detail::is_valid_cpp_ident(prefix)) {
    std::cerr << "エラー: -p/--prefix は有効な C++ 識別子（非予約語）である必要があります: " << prefix << "\n";
    return 1;
  }

  /** @brief バイナリバイトコードデータのバッファ（-e のシリアライズ結果または .bc ファイルの内容） */
  std::string binary_data;

  if (!expr_tmpl.empty()) {
    /* ---- パス A: テンプレート文字列から直接生成 ---- */
    /* engine でテンプレートをコンパイルし、バイトコードをバイナリ形式にシリアライズする。
       シリアライズ後は load_bytecode で読み込むことで、code_generator とのインタフェースを統一する。 */
    injamm::engine<DummyCtx> eng(expr_tmpl);
    auto const& real_bc = eng.get_bytecode();
    if (real_bc.error.has_error()) {
      std::cerr << "エラー: " << real_bc.error.message() << "\n";
      return 1;
    }
    std::ostringstream ss;
    auto ec = injamm::save_bytecode(real_bc, ss);
    if (ec != injamm::error_code::none) {
      std::cerr << "エラー: バイトコードのシリアライズに失敗しました\n";
      return 1;
    }
    binary_data = ss.str();
  } else {
    /* ---- パス B: .bc ファイルから読み込み（従来のパス） ---- */
    std::ifstream file(input_path, std::ios::binary | std::ios::ate);
    if (!file) {
      std::cerr << "エラー: " << input_path << " を開けません\n";
      return 1;
    }
    auto size = file.tellg();
    file.seekg(0);
    binary_data.resize(static_cast<std::size_t>(size));
    file.read(binary_data.data(), size);
  }

  /* バイトコードとして解析（v7: ライブラリローダに委譲し、3 reader 共通の検証規則を適用） */
  auto loaded = injamm::load_bytecode<DummyCtx>(std::span<const std::uint8_t>(
      reinterpret_cast<const std::uint8_t*>(binary_data.data()), binary_data.size()));
  if (!loaded) {
    std::cerr << "エラー: バイトコードの解析に失敗しました: " << loaded.error().message() << "\n";
    return 1;
  }
  /* 生成器入力型へ変換（loaded は str_arg1 の寿命を担保するため main の間生存） */
  auto bc = to_bc_bytecode(*loaded);

  /* C++ コード生成 */
  code_generator gen(type_name, ns, prefix, no_simd);
  auto code = gen.generate(bc);
  if (!code) {
    std::cerr << "エラー: このテンプレートはコード生成に対応していない機能を含みます: "
              << gen.unsupported_feature() << "\n";
    return 1;
  }

  /* 生成されたコードをファイルに書き出し */
  std::ofstream out(output_path);
  if (!out) {
    std::cerr << "エラー: " << output_path << " を開けません\n";
    return 1;
  }
  out << *code;

  std::cout << "Generated: " << output_path << "\n";
  return 0;
}
