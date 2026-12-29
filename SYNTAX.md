# injamm テンプレート構文リファレンス

本ドキュメントでは injamm が提供するすべてのテンプレート構文を、説明・サンプルコード・出力結果とともに網羅します。

テンプレート構文がどう処理されるのかは[こちら](https://toge.github.io/injamm-web-helper/)で確認できます。

**凡例:** 以下のサンプルで使用するデータ型:

```cpp
struct User {
  std::string name;
  int age{};
  bool active{};
};

struct Data {
  std::vector<User> users;
  std::string title;
};

// アグリゲート型ではメタデータの定義は省略可能です。
// ※ const char* / char* メンバを含む構造体や非アグリゲート型を VM / NTTP で
//   使用する場合は、C++23 の Glaze pure reflection が対象外となるため
//   glz::meta<T> の特殊化が必要です。
template <> struct glz::meta<User> {
  static constexpr auto value = glz::object("name", &User::name, "age", &User::age, "active", &User::active);
};
template <> struct glz::meta<Data> {
  static constexpr auto value = glz::object("users", &Data::users, "title", &Data::title);
};
```

---

## 1. 変数出力

### 1.1 HTML エスケープあり (`{{var}}`)

HTML 特殊文字 (`<`, `>`, `&`, `"`, `'`) をエスケープして出力します。

| テンプレート | データ                   | 出力                     |
| ------------ | ------------------------ | ------------------------ |
| `{{name}}`   | `User{"<b>Bob</b>", 30}` | `&lt;b&gt;Bob&lt;/b&gt;` |

```cpp
Data data{{{"Alice", 30}, {"Bob", 25}}, "Members"};
auto r = injamm::render<injamm::fixed_string("{{title}}")>(data);
// r == "Members"
```

### 1.2 生出力 / エスケープなし (`{{{var}}}`)

値をそのまま出力します（HTML エスケープなし）。ステンシルモード用。

| テンプレート | データ                   | 出力         |
| ------------ | ------------------------ | ------------ |
| `{{{name}}}` | `User{"<b>Bob</b>", 30}` | `<b>Bob</b>` |

```cpp
auto bc = injamm::engine<User>("{{{name}}}");
auto r = bc.render(User{"<b>Alice</b>", 30});
// r == "<b>Alice</b>"
```

### 1.3 複数変数

```cpp
auto bc = injamm::engine<User>("{{name}}: {{age}}");
auto r = bc.render(User{"Alice", 30});
// r == "Alice: 30"
```

### 1.4 コンテナ・文字列のサイズ (`{{field.size}}`)

ベクトル・マップ・セットの要素数、または `std::string` / `std::string_view` / `const char*`（`nullptr` は `0`）のバイト長を出力します。`std::size_t` として出力されるため、数値フィルターとの組み合わせも可能です。
`std::forward_list` 等の `size()` を持たない iterable も begin()/end() の走査で要素数を数えます（`std::optional` は値あり `1` / なし `0`）。

```cpp
struct Data {
  std::vector<User> users;
};

// engine
auto bc = injamm::engine<Data>("Total: {{users.size}} users");
auto r = bc.render(Data{{{"Alice", 30}, {"Bob", 25}}});
// r == "Total: 2 users"

// NTTP
auto r2 = injamm::render<injamm::fixed_string("Count: {{users.size}}")>(
  Data{{{"Alice", 30}, {"Bob", 25}}});
// r2 == "Count: 2"

// 空コンテナ
auto r3 = injamm::render<injamm::fixed_string("{{users.size}}")>(Data{});
// r3 == "0"
```

ドットパスの末尾にも `.size` を付けられます。また、フィルタ付きの `.size` は
要素数を値としてフィルタに渡します（VM / NTTP / AOT コード生成の 3 経路で同一挙動）。

```cpp
struct Info  { std::vector<std::string> tags{"a", "b"}; };
struct Item  { Info info; };
struct Data  { std::vector<Item> items{{}, {}}; Info info; };

// ループ内のドットパス .size（要素に無ければルート型を走査）
auto r4 = injamm::engine<Data>("{{#items}}[{{info.tags.size}}]{{/items}}").render(Data{});
// r4 == "[2][2]"

// フィルタ付き .size
auto r5 = injamm::engine<Data>("{{info.tags.size | add(10)}}").render(Data{});
// r5 == "12"
```

`.size` は emit 以外の経路（if / 比較 / セクション / 逆セクション / partial）でも
同じ専用オペランドとして解決されます（v7）。

```cpp
struct Data { std::vector<int> items{1, 2, 3}; };

// if 条件（非ゼロ = 真）
auto r1 = injamm::engine<Data>("{{#if items.size}}Y{{else}}N{{/if}}").render(Data{});
// r1 == "Y"

// 比較（整数との数値比較）
auto r2 = injamm::engine<Data>("{{#if items.size == 3}}Y{{else}}N{{/if}}").render(Data{});
// r2 == "Y"

// セクション / 逆セクション（非ゼロ / ゼロで本体を 1 回描画）
auto r3 = injamm::engine<Data>("{{#items.size}}Y{{else}}N{{/items.size}}").render(Data{});
// r3 == "Y"
auto r4 = injamm::engine<Data>("{{^items.size}}E{{/items.size}}").render(Data{});
// r4 == ""
```

> 同一セクション内での同名 base の `.size`（例: `{{#fl}}[{{fl.size}}]{{/fl}}`）は
> 束縛要素ではなく **root 側コンテナのサイズ** を指します（全エンジン共通）。

---

## 2. ネストパス (`{{foo.bar.baz}}`)

ドット区切りで構造体のネストフィールドにアクセスできます。

```cpp
struct Address { std::string city; std::string country; };
struct Person  { std::string name; Address addr; };

template <> struct glz::meta<Address> {
  static constexpr auto value = glz::object("city", &Address::city, "country", &Address::country);
};
template <> struct glz::meta<Person> {
  static constexpr auto value = glz::object("name", &Person::name, "addr", &Person::addr);
};

auto bc = injamm::engine<Person>("{{addr.city}}, {{addr.country}}");
auto r = bc.render(Person{"Alice", {"NYC", "USA"}});
// r == "NYC, USA"

// 配列インデックスアクセス（ベクタ等）: 数値セグメントで要素を参照
// {{items.0}} → 先頭要素、{{items.0.name}} → 先頭要素の name フィールド
// 範囲外インデックスは空出力（エラーなし）
```

---

## 3. ルートコンテキストアクセス (`{{root.field}}`)

ルートコンテキストのフィールドに直接アクセスします。セクション（ループ）内から外側のデータを参照する際に使用します。

| テンプレート     | 出力      |
| ---------------- | --------- |
| `{{root.title}}` | `Members` |

```cpp
// ループ内からルートの title を参照
auto r = injamm::render<injamm::fixed_string(
  "{{#users}}{{name}} ({{root.title}}){{/users}}")>(Data{{{"Alice", 30}, {"Bob", 25}}, "Members"});
// r == "Alice (Members)Bob (Members)"
```

ネストしたルートフィールドも参照可能:

```cpp
struct RootData {
  std::string app_name;
  struct Inner { std::string version; } info;
};
// {{root.app_name}} → "injamm"
// {{root.info.version}} → "1.0"
```

> **注意:** `{{@root.field}}`（`@` 付き）は旧構文です。新しいコードでは `{{root.field}}`（`@` なし）を使用してください。

`{{root}}` 単体では、ルート型が文字列（`std::string` / `std::string_view` / `char*`）なら
その文字列（HTML エスケープあり）、整数・浮動小数・`bool`・`enum` など `serializable_v` の型なら
シリアライズ値を出力します。構造体・コンテナなどそれ以外の型では何も出力しません（空出力）。

```cpp
auto r = injamm::render<injamm::fixed_string("root={{root}}")>(Data{{{"Alice",30}}, "Members"});
// r == "root=" （Data は構造体なので {{root}} は空出力）
```

### 3.1 親スタック解決（Mustache 互換の暗黙参照）

セクション本体内の変数参照は、次の **canonical 順**（全エンジン VM / NTTP / AOT 共通）で解決されます。

1. 既知の current loop metadata（`loop.index` / `loop.is_first` 等）
2. 実在する current value / binding のフィールド
3. 外側ループの binding（束縛名の prefix 一致。`items.name` 等の完全キーで束縛要素を解決）
4. parent loop metadata（`loop.parent.*`。親ループが無い場合は実在フィールド走査へフォールバック）
5. root フィールド（コンパイル時に実証された場合は要素走査をスキップ）
6. absent（`unknown_key`）

このとき「完全キー」（束縛名を含む `items.n`）と「束縛からの相対キー」（除去済みの `n`）は
別概念として扱われ、束縛リゾルバは常に完全キーを受け取って内部で 1 回だけ束縛名を除去します
（二重除去は型レベルで排除）。

```cpp
struct Data {
  std::string title{"Members"};
  std::vector<User> users;  // User{name, age}
};
// {{title}} は User に存在しないためルートの title に解決される
auto r = injamm::render<injamm::fixed_string(
  "{{#users}}{{name}} ({{title}}){{/users}}")>(data);
// r == "Alice (Members)Bob (Members)"
```

- 解決は**コンパイル時**（バイトコード生成時）に行われるため、実行時のコストは
  明示的な `{{root.field}}` と同等（ベンチマークで同等〜同等以上を確認）。
- 現在の要素が外側と同名フィールドを持つ場合は**内側が優先**されます
  （シャドウイング。Mustache と同じ）。
- 同一セクション名の自己参照（`{{#items}}{{items}}{{/items}}`）は **束縛（現在要素）を優先** します。
- `loop.*` メタとユーザー定義フィールドの衝突では **メタが優先** されます
  （`{{loop.index}}` はメタ値、`{{index}}` はユーザーフィールド）。
- ルート参照の明示指定 `{{root.field}}` は従来どおり使用でき、暗黙解決より優先されます。
  `root.` は出力（`{{root.x}}` / `{{{root.x}}}`）だけでなく、フィルタ（`{{root.x | ...}}`）、
  `{{#if root.x}}` / 比較の左右辺、セクション / 逆セクション（`{{#root.items}}`）でも
  ルート型のみを対象に解決します（VM / NTTP / AOT 共通）。`root.items.size` も同様です。
  partial 内でも明示 `root.` は値側へフォールバックしません（比較の右辺 `.size` を含む）。
  論理条件（`root.flag && root.n` / `!root.flag`）と `.size` を含む論理条件も同じ規則です。
  ルート型に存在しない `root.field` は値側で同名フィールドを探しません
  （出力・`.size` は `unknown_key`、条件/比較/セクションでは偽・空として扱われます）。
- 制限:
  - map 反復要素などコンパイル時に型が確定しないコンテキスト内では
    暗黙解決は行われません（`{{root.field}}` の明示指定を使用してください）。
  - ネストしたルートパス（`{{info.version}}`）の暗黙解決は engine<T> のみ対応
    （NTTP では `{{root.info.version}}` の明示指定を使用）。
  - 外側のセクション要素への暗黙参照（`{{#teams}}{{#members}}{{team_name}}...`）
    は engine<T> のみ対応。

---

## 4. 現在コンテキストの出力 (`{{this}}` / `{{.}}` / `{{&var}}`)

現在のコンテキスト値をそのままシリアライズして出力します。主に `std::map` や構造体の全フィールド反復で値を取得するために使用します。

- `{{this}}` : 現在のコンテキスト値
- `{{.}}` : `{{this}}` の別名（Mustache 互換）
- `{{&var}}` : `{{{var}}}` と同じ生出力（HTML エスケープなし、Mustache 互換）

```cpp
struct MapData {
  std::map<std::string, int> scores{{"alice", 95}, {"bob", 87}};
};
// {{#scores}}{{loop.key}}={{this}} {{/scores}}
// → "alice=95 bob=87 "

// {{.}} は {{this}} と同等
// {{#users}}{{this.name}} == {{#users}}{{name}} の要素を this 経由で参照する例もあるが
// より直接的には {{.}} / {{this}} は map/set 反復やプリミティブ配列で有用

// {{&var}} は {{{var}}} の別名
auto bc = injamm::engine<User>("{{&name}}");
bc.render(User{"<b>Alice</b>", 30}); // → "<b>Alice</b>"（エスケープなし）

// フィルタ付きでも使用可
auto bc2 = injamm::engine<User>("{{&name | upper}}"); // → "<B>ALICE</B>" 相当をエスケープなし
```

---

## 5. セクション（ループ / 条件付きブロック）

### 5.1 基本セクション (`{{#section}}...{{/section}}`)

配列の場合は各要素に対してボディを繰り返し描画します。真偽値/数値/文字列の場合は真と評価されれば一度だけ描画します（文字列は文字単位で反復せず 1 回評価）。

**真理値判定:**
- 非ゼロ数値 → 真
- 非空文字列 → 真
- `true` → 真
- 非ヌルポインタ → 真
- 空配列/空マップ → 偽
- `0` / `false` / 空文字列 → 偽

> **注記**: `{{#x}}` / `{{^x}}` / `{{#if x}}` はすべてこの同じ判定に従います。
> かつて `{{#count}}`（数値セクション）のみ常に偽扱いで `{{^count}}`・`{{#if count}}`
> と食い違っていましたが、現在は「非ゼロ = 真」で統一されています。
> セクション本体内の {{^x}} も、ルートのみに存在するキーを親スタック探索で解決します。

```cpp
// 配列ループ
auto r = injamm::render<injamm::fixed_string(
  "{{#users}}{{name}}({{age}}) {{/users}}")>(Data{{{"Alice", 30}, {"Bob", 25}}, ""});
// r == "Alice(30) Bob(25) "

// 真偽値セクション
struct BoolData { bool flag; };
auto bc = injamm::engine<BoolData>("{{#flag}}active{{/flag}}");
bc.render(BoolData{true});   // r == "active"
bc.render(BoolData{false});  // r == ""
```

**閉じタグ:** セクションの閉じタグ名は開きタグと一致させる必要があります。`{{#user}}...{{/users}}` のような取り違えは構文エラー（`syntax_error`）になります。未閉鎖のセクションは `unexpected_end`、トップレベルの余分な閉じタグ（`{{#a}}...{{/a}}{{/a}}` の最後のタグ等）は `syntax_error`（stray closing tag）になります。`if` は `{{/if}}`、`loop.*` セクションは `{{/loop.*}}` で閉じます（セクションフィルタ付きはベース名で閉じる）。これらの検証は `engine<T>` と NTTP `render<>` の両方で同一規則です。

### 5.2 逆セクション (`{{^section}}...{{/section}}`)

セクションが偽/空のときにボディを描画します。

```cpp
auto bc = injamm::engine<BoolData>("{{^flag}}inactive{{/flag}}");
bc.render(BoolData{false}); // r == "inactive"
```

### 5.3 存在チェック (`{{#exists var}}...{{/exists}}`)

変数が存在し、かつ真と評価できる場合に描画します。`{{^exists var}}` で否定形。

```cpp
auto bc = injamm::engine<User>("{{#exists name}}{{name}}{{/exists}}");
// name が存在すれば描画、空文字列なら描画しない
```

### 5.4 ネストセクション

セクションは入れ子にできます。内側のセクションは外側のループごとに評価されます。

```cpp
struct Company {
  std::string name;
  std::vector<Person> employees;
};
// {{#employees}}{{name}}@{{company_name}}{{/employees}}
```

### 5.5 セクション with else / 逆セクション with else

セクション / 逆セクションは `{{else}}` 節を持てます。空/偽の場合に else 節を描画します。

```cpp
auto bc = injamm::engine<Data>("{{#users}}{{name}}{{else}}no users{{/users}}");
bc.render(Data{}); // r == "no users"
bc.render(Data{{{"Alice",30}}, ""}); // r == "Alice"

auto bc2 = injamm::engine<BoolData>("{{^flag}}inverted{{else}}truthy{{/flag}}");
bc2.render(BoolData{true});  // r == "truthy"
bc2.render(BoolData{false}); // r == "inverted"

// else はセクション本体の後続コンテンツとも共存
auto bc3 = injamm::engine<Data>("before{{#users}}{{name}}{{else}}empty{{/users}}after");
```

### 5.6 セクションフィルタ（パイプライン）

セクションキーに `|` でフィルタを連結し、反復する要素集合を加工できます。複数連結時は左から右に順に適用されます。変数・条件式・セクションともに最大 4 フィルタです。5 個目を指定すると `syntax_error` になります。

| フィルタ | 説明 | 例 |
| -------- | ---- | -- |
| `reverse` | 要素順を反転 | `{{#items \\| reverse}}` |
| `take(n)` | 先頭 n 個のみを残す | `{{#items \\| take(3)}}` |
| `skip(n)` | 先頭 n 個を捨てる | `{{#items \\| skip(2)}}` |
| `take_last(n)` | 末尾 n 個のみを残す | `{{#items \\| take_last(2)}}` |
| `skip_last(n)` | 末尾 n 個を捨てる | `{{#items \\| skip_last(1)}}` |
| `stride(n,m)` | n 個取得して m 個飛ばすことを繰り返す | `{{#items \\| stride(2,1)}}` |
| `join("sep")` | 要素間に区切り文字列を挿入（出力時に結合。`join("")` は空区切りとして有効。引用符内の `\|` はフィルタ区切りとして扱わないため `join("\|")` も書ける）。区切りには固定長エスケープ（`\n` `\t` `\r` `\0`）が使え、NUL・制御文字を含む区切りも明示バイト長で安全に出力される | `{{#items \| join(", ")}}` |

フィルタは**左から右に畳み込まれます**。各フィルタは直前のフィルタの結果シーケンスに対して適用されるため、`stride(1,1) | skip(1)` は「stride 結果 `[1,3,5]` の先頭 1 を捨てる」=`[3,5]` になります。

`begin()` を複数回呼べない単一パス前方レンジ（`injamm::detail::is_single_pass_range_v<T> = true` を特殊化した型）は、事前走査・再走査をせず 1 本のイテレータで前方ストリーミングします（VM `engine<T>` の `forward_iterable` 分岐のみ対応。NTTP / AOT は非対応）。`take` / `skip` / `stride` / `join` は先頭基準で適用でき、`take` の上限到達後は残りを読み切りません。`reverse` / `take_last` / `skip_last` は `type_mismatch` エラー、`size()` を持たない単一パスレンジの `.size` 参照も `type_mismatch` エラーになります（比較式・真偽判定・ループ束縛経由の `.size` を含む）。`size()` を持たない場合は総数が不明なため、ループ内では `loop.size` / `loop.is_last` は確定しません（`size()` を持つ場合は確定します）。**注意**: `size()` / `empty()` を持たない単一パス前方レンジの `#if` / `^`（および `#if !`）は `begin() != end()` で真偽を判定するため、判定時に `begin()` を 1 回呼び出してカーソルを消費します。判定後に同じレンジを `{{#sp}}` 等で再走査すると `begin()` が 2 回呼ばれ、型によっては assert や先頭要素の読み飛ばしが発生します（同じ単一パスレンジを条件判定と描画に併用しないでください）。`size()` または `empty()` を持つ単一パスレンジはそちらで判定するため `begin()` を消費しません。

**種別が混在するフィルタチェーン**（数値フィルタと文字列フィルタの混合）も
記述どおり左から右に適用されます（v7）。

```cpp
struct Data { int qty{3}; };
// add(1) → "4" → repeat(2) → "44"（逆順 repeat → add なら "33"）
auto r = injamm::engine<Data>("{{qty | add(1) | repeat(2)}}").render(Data{});
// r == "44"
```

ルートが `std::vector<int>` などの bare コンテナの場合は、コンテナ全体を参照するキー `.` を
セクション / 逆セクションに使います（`{{#this}}` や `{{#items}}` では反復されません）。
以下はすべて `{{#. | ...}}...{{/.}}` 形式の例です。

```cpp
// {1,2,3,4,5,6} に対して stride(1,1) → [1,3,5]、その後 skip(1) → [3,5]
auto rs = injamm::engine<std::vector<int>>("{{#. | stride(1,1) | skip(1)}}{{this}}{{/.}}");
rs.render(std::vector<int>{1,2,3,4,5,6}); // → "35"

// reverse + take + loop 変数はフィルタ後の集合に対して計算される
auto r = injamm::render<injamm::fixed_string(
  "{{#. | reverse | take(2)}}[{{loop.index}}:{{this}}]{{/.}}")>(
  std::vector<int>{1,2,3,4,5});
// r == "[0:5][1:4]"

// join はセクション内の {{this}} 出力を区切り文字で結合
// （continue で描画を飛ばした要素の前後にも余分な区切りは出力されない）
auto r2 = injamm::render<injamm::fixed_string(
  "{{#. | join(\", \")}}{{this}}{{/.}}")>(std::vector<std::string>{"a","b","c"});
// r2 == "a, b, c"

// 末尾要素を continue しても trailing delimiter は出力されない
auto r2b = injamm::render<injamm::fixed_string(
  "{{#. | join(\", \")}}{{#if loop.is_last}}{{#continue}}{{/if}}{{this}}{{/.}}")>(
  std::vector<std::string>{"a","b","c"});
// r2b == "a, b"

// 出力後に continue した要素は、その出力も区切りも破棄される
auto r2c = injamm::render<injamm::fixed_string(
  "{{#. | join(\", \")}}<{{this}}>{{#if loop.index == 1}}{{#continue}}{{/if}}{{/.}}")>(
  std::vector<int>{1, 2, 3});
// r2c == "<1>, <3>"

// 区切りに '|' を含めることもできる（引用符内のパイプはフィルタ区切りとして扱わない）
auto r2d = injamm::render<injamm::fixed_string(
  "{{#. | join(\"|\")}}{{this}}{{/.}}")>(std::vector<int>{1, 2, 3});
// r2d == "1|2|3"

// stride
auto r3 = injamm::engine<std::vector<int>>("{{#. | stride(2,1)}}{{this}} {{/.}}");
r3.render(std::vector<int>{1,2,3,4,5}); // → "1 2 4 5 " 等（2取得1スキップの繰り返し）
```

---

## 6. 条件分岐

### 6.1 if (`{{#if cond}}...{{/if}}`)

条件式が真の場合にボディを描画します。セクションと同じ真理値判定を用います。

```cpp
auto bc = injamm::engine<User>("{{#if age}}adult{{/if}}");
bc.render(User{"Alice", 20}); // r == "adult"
bc.render(User{"Bob", 0});    // r == ""
```

### 6.2 if/else (`{{#if cond}}...{{else}}...{{/if}}`)

```cpp
auto r = injamm::render<injamm::fixed_string(
  "{{#if age}}{{name}} is adult{{else}}{{name}} is minor{{/if}}")>(User{"Bob", 0});
// r == "Bob is minor"
```

### 6.3 直接比較 (`{{#if lhs op rhs}}...{{/if}}`)

`==`, `!=`, `<`, `<=`, `>`, `>=` をサポートします。右辺には整数リテラル、文字列リテラル、または別の変数を指定できます。文字列同士の比較は `==` / `!=` に加えて `<` / `<=` / `>` / `>=` も辞書順で評価し、引用符内の演算子やエスケープされた引用符は比較演算子として扱いません。VM / NTTP / AOT で同じ規則です。

```cpp
auto bc = injamm::engine<User>("{{#if age == 18}}exactly 18{{/if}}");
bc.render(User{"Alice", 18}); // r == "exactly 18"

// !=
auto r = injamm::render<injamm::fixed_string(
  "{{#if age != 0}}non-zero{{/if}}")>(User{"Alice", 25});
// r == "non-zero"

// 直接大小比較
auto r2 = injamm::render<injamm::fixed_string(
  "{{#if age >= 18}}adult{{else}}minor{{/if}}")>(User{"Alice", 25});
// r2 == "adult"

// 文字列リテラル比較
auto r3 = injamm::render<injamm::fixed_string(
  "{{#if name == \"Alice\"}}match{{/if}}")>(User{"Alice", 25});
// r3 == "match"

// 文字列の辞書順比較（RHS 文字列リテラル内の演算子は比較演算子として扱わない）
auto r4 = injamm::render<injamm::fixed_string(
  "{{#if name < \"Alice==Bob\"}}lt{{/if}}")>(User{"Alice", 25});
// r4 == "lt"
```

別の変数との比較:

```cpp
struct Pair {
  int lhs{};
  int rhs{};
};

template <> struct glz::meta<Pair> {
  static constexpr auto value = glz::object("lhs", &Pair::lhs, "rhs", &Pair::rhs);
};

auto bc = injamm::engine<Pair>("{{#if lhs > rhs}}gt{{/if}}");
bc.render(Pair{10, 3}); // r == "gt"
```

型が混在する場合の扱い（VM / NTTP / AOT で同じ規則）:

- **数値と数値文字列**: 文字列側が整数として解釈できる場合は数値比較します
  （`{{#if target == numstr}}`、`numstr == "20"` は真）。
  動的な整数文字列も `long long` の範囲外なら `unsigned long long` として再解析し、
  `UINT64_MAX` 近傍の桁落ちを避けます。通常の整数または整数文字列は
  **signed 64bit → unsigned 64bit → 有限浮動小数** の順で分類されます。
- **数値と小数文字列 / 浮動小数リテラル**: 小数点を含む文字列は浮動小数として、
  `1.5` のような浮動小数リテラルは `double` で比較します（`{{#if price == 19.99}}`）。
  整数と浮動小数の文字列変換は分離しています。
- **数値と非数値文字列**: 等しくないため `==` は常に偽、`!=` は常に真です。
- **空文字リテラル**（`{{#if s == ""}}`）は「RHS を省略した真偽判定」とは別の
  文字列比較として扱われます（RHS なしは `{{#if s}}` 真偽判定に落ちます）。
- **enum と列挙子名**: 文字列リテラルや文字列変数が列挙子名として解決できる場合は
  その値と比較します（`{{#if color == "green"}}`）。ループ要素の enum フィールドでも
  動作します。
- **`loop.*` メタ右辺と inactive 状態**: `{{#if x == loop.index}}` の右辺メタは
  ループ内でのみ解決されます。ループ外（inactive）では **0 と比較せず未解決** として
  比較全体が偽になります（LHS の `loop.*` / `loop.parent.*` も同じ規則）。
- **`.size` 左辺・右辺**: `{{#if items.size == 2}}` / `{{#if x == items.size}}` の
  両方をサポートします（「1.4 コンテナのサイズ」参照）。
- **符号付き / 符号なし整数**: 符号が混在する比較（`{{#if signed0 < unsigned_max}}`）は
  桁落ちせず数学的な大小で判定します（負の符号付きは任意の非負符号なしより小さい）。
  符号なし 64bit の最大値と `long long` へのキャストで負になる値も正しく比較されます。
  `std::optional<unsigned long long>` の有効値も 0/-1 に潰さず、浮動小数・数値文字列の
  左辺と `UINT64_MAX` の比較も `double` への符号付き変換を経由しません。
- **64bit 整数リテラル**: `int` 範囲外の RHS は符号付き/符号なし 64bit の型付き Literal として
  保持し、`UINT64_MAX` 近傍でも `double` に丸めず厳密比較します
  （`18446744073709551615` / `-9223372036854775808` など）。
  動的な数値文字列 RHS についても同じ unsigned 64bit 精度を使います
  （`UINT64_MAX != "18446744073709551614"`）。
- **指数表記の浮動小数リテラル**: `1.5e1` / `2E-3` / `1.0e+2` を浮動小数リテラルとして
  受け付けます（VM / NTTP / AOT 共通。非有限値に飽和する指数は数値として扱いません）。
- **数値として解釈できない巨大文字列・アンダーフロー**: 桁数が過大で `double` が無限大に飽和する文字列や、
  非ゼロ桁がアンダーフローして `0` になる文字列は数値として扱わず、`==` は偽・`!=` は真になります。
  非正規化数（subnormal）は丸め先が `0` でない限り数値として扱い、最小非正規化数の半分未満（およびちょうどの偶数丸めで `0` になる境界）はアンダーフローとして拒否されます
  （inf や 0 との誤比較を避ける）。有限な浮動小数は VM / NTTP / AOT 共通で正しく最近接丸めされます
  （`1e308` のような境界値も指数表記どおりに解釈されます）。

```cpp
enum class Color { red, green, blue };
struct Elem  { Color color{Color::red}; };
struct Mixed {
  std::vector<Elem> items{{Color::red}, {Color::green}, {Color::blue}};
  int               target{20};
  std::string       numstr{"20"};
};

template <> struct glz::meta<Elem> {
  static constexpr auto value = glz::object("color", &Elem::color);
};
template <> struct glz::meta<Mixed> {
  static constexpr auto value =
    glz::object("items", &Mixed::items, "target", &Mixed::target, "numstr", &Mixed::numstr);
};

auto r = injamm::engine<Mixed>("{{#if target == numstr}}Y{{else}}N{{/if}}").render(d);
// r == "Y"

auto r2 = injamm::engine<Mixed>("{{#items}}{{#if color == \"green\"}}G{{else}}-{{/if}}{{/items}}").render(d);
// r2 == "-G-"
```

### 6.4 論理演算 (`{{#if a || b}}`, `{{#if a && b}}`, `{{#if !a}}`)

単純な論理演算として `||`, `&&`, `!` をサポートします。各オペランドの真偽値判定は通常の `if` と同じです。
二項論理演算子（`&&`, `||`）とフィルタチェーンの併用は仕様外で、フィルタは構文検証と4フィルタ上限チェックのみ行われ、条件評価には適用されません。
否定（`!`）とフィルタチェーンの併用（`{{#if !x | filter}}`）は 6.5 節のとおりフィルタ適用結果を否定した真偽で判定します。

```cpp
struct Flags {
  bool a{};
  bool b{};
};

template <> struct glz::meta<Flags> {
  static constexpr auto value = glz::object("a", &Flags::a, "b", &Flags::b);
};

auto r = injamm::render<injamm::fixed_string(
  "{{#if a || b}}on{{/if}}")>(Flags{false, true});
// r == "on"

auto r2 = injamm::render<injamm::fixed_string(
  "{{#if !a}}off{{/if}}")>(Flags{false, false});
// r2 == "off"
```

### 6.5 if + フィルター

フィルターを使って条件判定することもできます。`is_neg`, `eq(n)`, `ne(n)`, `gt(n)`, `gte(n)`, `lt(n)`, `lte(n)` フィルターが特に有用です。

```cpp
auto r = injamm::render<injamm::fixed_string(
  "{{#if age | gt(18)}}adult{{else}}minor{{/if}}")>(User{"Alice", 25});
// r == "adult"

// フィルターチェーン: age を 4 で割った余りが 2 と等しい
auto r2 = injamm::render<injamm::fixed_string(
  "{{#if age | mod(4) | eq(2)}}match{{/if}}")>(User{"Alice", 10});
// r2 == "match"

// 否定 + フィルター: フィルター適用結果を否定する（age != 25 なら真）
auto r3 = injamm::render<injamm::fixed_string(
  "{{#if !age | eq(25)}}YES{{else}}NO{{/if}}")>(User{"Alice", 26});
// r3 == "YES"

// is_neg
auto bc = injamm::engine<User>("{{#if age | is_neg}}negative{{else}}non-negative{{/if}}");
bc.render(User{"Alice", -5}); // r == "negative"
```

---

## 7. ループ制御

### 7.1 Break (`{{#break}}`)

ループを中断します。

`engine<T>` / NTTP / AOT で同じ制御フロー境界を使います。AOT でも break 後の同一反復内の後続出力は行われません。セクション本体の内側で break した場合は、そのセクションの残りだけを打ち切り、外側の反復は継続します（3 経路共通）。

```cpp
// 最初の要素でのみ break
auto r = injamm::render<injamm::fixed_string(
  "{{#users}}{{name}}{{#if loop.is_last}}.{{else}}{{#break}}{{/if}}{{/users}}")>(
  Data{{{"Alice", 30}, {"Bob", 25}, {"Charlie", 35}}, ""});
// r == "Alice"
```

### 7.2 Continue (`{{#continue}}`)

現在の反復をスキップし、次の要素へ進みます。

`engine<T>` / NTTP / AOT で同じ制御フロー境界を使います。AOT でも continue 後の同一反復内の後続出力は行われません。セクション本体の内側で continue した場合は、そのセクションの残りだけを打ち切り、外側のループが次の要素へ進みます（3 経路共通）。

```cpp
// {{loop.index}} が真（≠0）の要素をスキップ → 最初の要素のみ描画
auto r = injamm::render<injamm::fixed_string(
  "{{#users}}{{#if loop.index}}{{#continue}}{{/if}}{{name}}{{/users}}")>(
  Data{{{"Alice", 30}, {"Bob", 25}}, ""});
// r == "Alice"
```

---

## 8. ループ変数

セクション（配列ループ）内でのみ有効な特殊変数です。

| 変数                | 説明                         | 例               |
| ------------------- | ---------------------------- | ---------------- |
| `{{loop.index}}`    | 0 始まりのインデックス       | `0`, `1`, `2`    |
| `{{loop.index1}}`   | 1 始まりのインデックス       | `1`, `2`, `3`    |
| `{{loop.size}}`     | ループの総要素数             | `3`              |
| `{{loop.is_first}}` | 最初の要素なら `true`        | `true` / `false` |
| `{{loop.is_last}}`  | 最後の要素なら `true`        | `true` / `false` |
| `{{loop.is_even}}`  | 偶数インデックスなら `true`  | `true` / `false` |
| `{{loop.is_odd}}`   | 奇数インデックスなら `true`  | `true` / `false` |
| `{{loop.key}}`      | 現在のキー名（マップ反復時）またはフィールド名（reflectable struct 反復時） | `"alice"`        |
| `{{loop.parent.*}}` | 親ループの loop 変数         | `{{loop.parent.index}}` |

ループ変数は通常の変数と同様に `{{{loop.index}}}` / `{{&loop.key}}` の生出力や
`{{loop.index | add(1)}}` / `{{loop.key | upper}}` のフィルタチェーンに渡せます
（`loop.parent.*` も同様）。VM / NTTP で動作し、AOT でも既知の `loop.*` / `loop.parent.*`
（`loop.key` 系を除く）は動作します。

> **AOT (injamm_codegen) の制約**: `{{loop.key}}` と `{{loop.parent.key}}` は反復キー（マップのキーおよび reflectable struct のフィールド名）が
> 生成コードのループ文脈に存在しないため AOT 未対応です。emit・if・比較の右辺を含む全命令種別で
> 生成時に明確なエラーで拒否されるため、これらのテンプレートは VM (`injamm::engine`) /
> NTTP (`render<"...">`) を使用してください。

```cpp
// ループ変数の使用例
auto r = injamm::render<injamm::fixed_string(
  "{{#users}}{{loop.index}}:{{name}}{{#if loop.is_last}}.{{else}}, {{/if}}{{/users}}")>(
  Data{{{"Alice", 30}, {"Bob", 25}, {"Charlie", 35}}, ""});
// r == "0:Alice, 1:Bob, 2:Charlie."
```

ループ変数は `{{#loop.is_first}}...{{/loop.is_first}}` のようにセクションキーとしても使用できます（§8.1-8.6 参照）。
またネストしたループでは `parent` を連結して親ループの変数にアクセスできます。

**比較式でのループ変数**（`{{#if loop.index == 1}}` 等）では、`loop.*` / `loop.parent.*` は数値化されます
（`is_first` / `is_last` / `is_even` / `is_odd` は真偽値を `0` / `1` として比較）。右辺が変数のとき
（`{{#if loop.index == loop.parent.index}}`、`{{#if score == target}}` 等）も同様に実行時解決されます。

**未知のメンバー**（`{{#if loop.foo}}` 等の、`loop` の既知メンバー以外）はメタ変数ではなく
値側の実在フィールドとして解決されます（現在値 → ルートの順で `loop.foo` / ドットパスを走査）。
ループ内でも要素側に実在しなければルート型のフィールドが使われます。

```cpp
struct RootLoop { std::string foo{"ROOT"}; };
struct RootLoopData {
  std::vector<std::string> items{"a", "b"};
  RootLoop                 loop;
};

// 要素に loop フィールドが無い場合はルート型の loop.foo にフォールバック
auto r = injamm::engine<RootLoopData>("{{#items}}[{{loop.foo}}]{{/items}}").render(d);
// r == "[ROOT][ROOT]"
```

```cpp
struct Group {
  std::vector<int> items;
};
struct Nested {
  std::vector<Group> groups;
};

template <> struct glz::meta<Group> {
  static constexpr auto value = glz::object("items", &Group::items);
};
template <> struct glz::meta<Nested> {
  static constexpr auto value = glz::object("groups", &Nested::groups);
};

auto r = injamm::render<injamm::fixed_string(
  "{{#groups}}{{#items}}({{loop.parent.index}}/{{loop.index}}={{this}}){{/items}}{{/groups}}")>(
  Nested{{{{1, 2}}, {{3}}}});
// r == "(0/0=1)(0/1=2)(1/0=3)"
```

### 8.1 `{{#loop.is_first}}...{{/loop.is_first}}`

先頭要素のみ描画します。

```cpp
auto r = injamm::render<injamm::fixed_string(
  "{{#users}}{{#loop.is_first}}<{{name}}>{{/loop.is_first}}{{/users}}")>(
  Data{{{"Alice", 30}, {"Bob", 25}, {"Charlie", 35}}, ""});
// r == "<Alice>"
```

### 8.2 `{{#loop.is_last}}...{{/loop.is_last}}`

末尾要素のみ描画します。

```cpp
auto r = injamm::render<injamm::fixed_string(
  "{{#users}}{{name}}{{#loop.is_last}}.{{else}}, {{/loop.is_last}}{{/users}}")>(
  Data{{{"Alice", 30}, {"Bob", 25}}, ""});
// r == "Alice, Bob."
```

### 8.3 `{{^loop.is_first}}...{{/^loop.is_first}}`

先頭以外の要素を描画します。

```cpp
auto r = injamm::render<injamm::fixed_string(
  "{{#users}}{{^loop.is_first}}, {{/^loop.is_first}}{{name}}{{/users}}")>(
  Data{{{"Alice", 30}, {"Bob", 25}, {"Charlie", 35}}, ""});
// r == "Alice, Bob, Charlie"
```

### 8.4 `{{^loop.is_last}}...{{/^loop.is_last}}`

末尾以外の要素を描画します。

```cpp
auto r = injamm::render<injamm::fixed_string(
  "{{#users}}{{name}}{{^loop.is_last}}, {{/^loop.is_last}}{{/users}}")>(
  Data{{{"Alice", 30}, {"Bob", 25}}, ""});
// r == "Alice, Bob."
```

loop.* セクションは `{{else}}` 節をサポートします（if 構文と同一機構で処理されます）。

```cpp
auto r = injamm::render<injamm::fixed_string(
  "{{#users}}{{#loop.is_first}}F{{else}}N{{/loop.is_first}}{{/users}}")>(
  Data{{{"Alice", 30}, {"Bob", 25}}, ""});
// r == "FN"
```

### 8.5 `{{#loop.key}}...{{/loop.key}}`

現在のキーが空でない（マップ反復中である）場合に本体を描画します。ベクタ反復時は
キーが空のため else 節側が描画されます。

```cpp
auto r = injamm::engine<MapData>("{{#config}}{{#loop.key}}K{{else}}E{{/loop.key}}{{/config}}").render(map_data);
// r == "KK"（マップ反復時は常にキーが存在）

auto r2 = injamm::engine<VecData>("{{#items}}{{#loop.key}}K{{else}}E{{/loop.key}}{{/items}}").render(vec_data);
// r2 == "EEE"（ベクタ反復時はキーが空）
```

### 8.6 `{{#loop.parent.is_first}}...{{/loop.parent.is_first}}`

ネストしたループで親ループのメタデータを条件にします。親ループが実在する場合は
その真偽で本体を 1 回だけ描画し、親が存在しない場合は実在フィールドの走査に
フォールバックします（`loop.parent.*` という名前の実在フィールドがある場合の扱い）。

```cpp
auto r = injamm::render<injamm::fixed_string(
  "{{#groups}}{{#items}}{{#loop.parent.is_first}}P{{else}}E{{/loop.parent.is_first}}{{/items}}{{/groups}}")>(
  Nested{{{{1, 2}}, {{3}}}});
// r == "PPEE"（最初のグループの要素は P、それ以降は E）

auto r2 = injamm::render<injamm::fixed_string(
  "{{#groups}}{{#items}}{{^loop.parent.is_first}}N{{/loop.parent.is_first}}{{/items}}{{/groups}}")>(
  Nested{{{{1, 2}}, {{3}}}});
// r2 == "N"（2 番目のグループの要素のみ N）
```

---

## 9. コメント

### 9.1 Mustache スタイル (`{{! comment }}`)

テンプレートから取り除かれ、出力には含まれません。

```cpp
auto bc = injamm::engine<User>("Hello{{! this is a comment }} World!");
auto r = bc.render(User{"Alice", 30});
// r == "Hello World!"
```

`{{! ... }}` は以下の形を VM / NTTP 共通で扱います。

- タグ内の前後空白・`~` によるトリム指定（`{{ ! c }}`、`{{~! c ~}}`、`{{~! c}}`、`{{! c ~}}`、`{{~ ! c ~}}`、`{{ ~! c ~ }}` など。空白は space/tab のみ）
- 複数行コメント（`{{! line1\nline2 }}`）とネストした `{{ }}` を含むコメント
- 未閉鎖の `{{!` は最初の `{` をリテラルとして残し、後続の `{{name}}` 等は通常タグとして処理します
- 改行を `~` や `!` の前に置く `{{\n! c }}` / `{{~\n! c ~}}` はコメントとして解釈されず、VM / NTTP とも `unknown_key` エラーになります
- `trim_blocks=true` では `{{! ... }}` の直後の改行（LF / CRLF / CR）を除去します。`{# ... #}` は `}}` で閉じないため `trim_blocks` の対象外です（VM / NTTP 共通）
- `lstrip_blocks=true` はコメントタグをブロックタグとして扱わないため、コメント直前のインデントは保持されます。`trim_blocks` と併用してもコメント行のインデントを保持し、次行のブロックタグ直前のみを lstrip します（VM / NTTP 共通）

### 9.2 injamm スタイル (`{# comment #}`)

`{{! }}` とは異なる構文です。`{#` と `#}` で囲みます。`{{#` タグとの混同を避けるため、`{` の直後に `#` が来た場合のみ認識されます。

```cpp
auto bc = injamm::engine<User>("Hello{# this is a comment #} World!");
// r == "Hello World!"
```

---

## 10. @var 定数置換 (`{{@var(name)}}`)

テンプレートをパースする**前**にプリプロセッサ的に展開されます。フィールド名のエイリアスやセクションキーのパラメータ化に使用します。

### 10.1 Runtime (engine)

```cpp
std::map<std::string, std::string, std::less<>> consts{
  {"f", "name"},
  {"s", "items"}
};
auto bc = injamm::engine<Data>("{{#@var(s)}}{{@var(f)}}{{/@var(s)}}", consts);
// 内部的に "{{#items}}{{name}}{{/items}}" としてコンパイル
auto r = bc.render(Data{{{"Alice"}, {"Bob"}}, ""});
// r == "AliceBob"
```

### 10.2 NTTP (render)

```cpp
// テンプレート引数で key, value を交互に渡す
auto r = injamm::render<"{{@var(f)}} | upper", "f", "name">(User{"alice", 25});
// コンパイル時に "{{name | upper}}" に展開
// r == "ALICE"
```

**再帰展開:** 値に `@var(yyy)` が含まれている場合は再帰的に展開します。

**共通規則（VM / NTTP）:**
- `@var(...)` は `{{...}}` / `{{{...}}}` タグ内でのみ展開され、タグ外のテキストは置換しません。
- 値の中の `@var(...)` は再帰的に展開します（深さ上限 100）。
- 循環参照は `syntax_error`、未定義キーは `unknown_key` エラーになります。
- 値が空文字列でも定義済みキーとして扱います（未定義扱いにはなりません）。
- NTTP でも `{{#partialdef name}}...{{/partialdef}}` と併用できます。

---

## 11. ホワイトスペース制御

### 11.1 `{{~ var ~}}` — タグ前後の空白トリム

`~` をタグの内側先頭/末尾に置くと、タグ直前/直後の空白行をトリムします。

```cpp
auto bc = injamm::engine<User>("  {{~name~}}  ");
auto r = bc.render(User{"Alice", 30});
// r == "Alice"
```

### 11.2 trim_blocks / lstrip_blocks

`engine<T>` の第3・第4引数で制御します。

```cpp
// trim_blocks: }} の直後の改行を除去
auto bc = injamm::engine<User>("a{{name}}\nb", true);  // trim_blocks=true
auto r = bc.render(User{"Alice", 30});
// r == "aAliceb"

// lstrip_blocks: ブロックタグ({{#}}/{{^}}/{{/}}/{{else}})の直前の空白を除去
auto bc2 = injamm::engine<User>("a\n  {{#active}}y{{/active}}", false, true);  // lstrip_blocks=true
// r == "a\ny"
```

---

## 12. 文字列フィルター

| フィルター    | 説明                  | 入力            | 出力            |
| ------------- | --------------------- | --------------- | --------------- |
| `upper`       | ASCII 小文字→大文字   | `"hello"`       | `"HELLO"`       |
| `lower`       | ASCII 大文字→小文字   | `"HELLO"`       | `"hello"`       |
| `capitalize`  | 先頭の文字を大文字    | `"hello"`       | `"Hello"`       |
| `title`       | 各単語の先頭を大文字  | `"hello world"` | `"Hello World"` |
| `trim`        | 前後の空白を除去（Python 空白セット） | `" \nhi\t "`   | `"hi"`         |
| `ltrim`       | 先頭の空白を除去（Python 空白セット） | `"  \nhi"`     | `"hi"`         |
| `rtrim`       | 末尾の空白を除去（Python 空白セット） | `"hi  \n"`     | `"hi"`         |
| `strip`       | trim の別名                           | `" \nhi\t "`   | `"hi"`         |
| `lstrip`      | ltrim の別名                          | `"  \nhi"`     | `"hi"`         |
| `rstrip`      | rtrim の別名                          | `"hi  \n"`     | `"hi"`         |
| `strip(chars)`| 指定文字集合を前後から除去           | `"xyhixy"`     | `"hi"`         |
| `left(n)`     | n 文字枠に左寄せ      | `"hi"`          | `"        hi"`  |
| `right(n)`    | n 文字枠に右寄せ      | `"hi"`          | `"hi        "`  |
| `center(n)`   | n 文字枠に中央寄せ    | `"hi"`          | `"   hi    "`   |
| `truncate(n)` | n 字超を n-3 字+`...` | `"hello world"` | `"hello wo..."` |
| `substr(n)`   | n 文字目から末尾まで（範囲外開始は空） | `"hello"`       | `"llo"`         |
| `substr(n,m)` | n 文字目から m 文字（m<0 は末尾まで）  | `"hello"`       | `"el"`          |
| `replace`     | 引数なし: 改行を空白に置換 | `"a\nb"`        | `"a b"`         |
| `replace(old,new)` | 文字列置換（全一致を置換） | `"a-b"` | `"a_b"` (`replace("-", "_")`) |
| `urlencode`   | RFC 3986 percent エンコード（unreserved 以外を `%XX` へ） | `"a b&c~"` | `"a%20b%26c~"` |
| `default("fb")` | 空文字列の場合に代替値を出力 | `""` | `"fb"` |
| `safe`        | HTML エスケープを無効化（`{{{var}}}` と同等） | `"<b>"` | `"<b>"` |
| `json`        | JSON エンコード（`to_json` の別名） | `"a\"b"` | `"\"a\\\"b\""` |
| `indent(n)`   | 改行後に n 個の空白を挿入 | `"a\nb"` | `"a\n    b"` (`indent(4)`) |
| `pad(n)` / `pad(n,"s")` | n 文字幅までパディング（文字列指定可） | `"hi"` | `"hi___"` (`pad(5,"_")`) |
| `pluralize("one","many")` | 数値が 1 なら第1引数、以外は第2引数（小数は 1 以外なら複数形、非数値はそのまま） | `1` / `2` | `"item"` / `"items"` |
| `repeat(n)`   | 文字列を n 回繰り返し | `"ab"` | `"ababab"` (`repeat(3)`) |
| `format("fmt")` | `std::format` / chrono `format` による書式化 | `42` / chrono | `"00042"` (`format("05")`) |

`format` の不正な書式指定は `invalid_format` を返します（`-fno-exceptions` ビルドでも型ごとの文法・幅/精度/型文字を事前検証して abort しません）。

```cpp
auto r = injamm::render<injamm::fixed_string("{{name | upper}}")>(User{"hello", 0});
// r == "HELLO"

auto bc = injamm::engine<User>("{{name | left(10) | upper}}");
auto r2 = bc.render(User{"hi", 0});
// r2 == "HI        "
```

---

## 13. 整数フィルター

| フィルター    | 説明              | 入力      | 出力        |
| ------------- | ----------------- | --------- | ----------- |
| `abs`         | 絶対値            | `-42`     | `42`        |
| `neg`         | 符号反転          | `42`      | `-42`       |
| `hex`         | 16進数            | `255`     | `ff`        |
| `oct`         | 8進数             | `64`      | `100`       |
| `bin`         | 2進数             | `5`       | `101`       |
| `mod(n)`      | n で割った余り    | `10`      | `2`         |
| `numify`      | 3桁カンマ区切り   | `1234567` | `1,234,567` |
| `zerofill(n)` | n 桁ゼロ埋め      | `42`      | `00042`     |
| `is_neg`      | 負数判定          | `-5`      | `true`      |
| `eq(n)`       | n と等しい        | `25`      | `true`      |
| `ne(n)`       | n と異なる        | `25`      | `false`     |
| `gt(n)`       | n より大きい      | `25`      | `true`      |
| `gte(n)`      | n 以上            | `18`      | `true`      |
| `lt(n)`       | n 未満            | `5`       | `true`      |
| `lte(n)`      | n 以下            | `5`       | `true`      |
| `add(n)`      | n を加算          | `10`      | `13`        |
| `sub(n)`      | n を減算          | `10`      | `7`         |
| `mul(n)`      | n を乗算          | `10`      | `30`        |
| `div(n)`      | n で除算（切捨）  | `10`      | `3`         |

`add` / `sub` / `mul` の整数演算結果が 64bit 符号付き整数の範囲を超える場合は、
`LLONG_MAX` / `LLONG_MIN` に飽和します（VM / NTTP / AOT 共通）。

```cpp
auto r = injamm::render<injamm::fixed_string("{{age | numify}}")>(User{"Alice", 1234567});
// r == "1,234,567"

auto bc = injamm::engine<User>("{{age | zerofill(5)}}");
auto r2 = bc.render(User{"Alice", 42});
// r2 == "00042"

// if 条件と組み合わせ
auto r3 = injamm::render<injamm::fixed_string(
  "{{#if age | eq(18)}}exactly 18{{/if}}")>(User{"Alice", 18});
// r3 == "exactly 18"

// 四則演算フィルター
auto r4 = injamm::render<injamm::fixed_string("{{age | add(10)}}")>(User{"Alice", 25});
// r4 == "35"

auto r5 = injamm::render<injamm::fixed_string("{{age | sub(3)}}")>(User{"Alice", 25});
// r5 == "22"

auto r6 = injamm::render<injamm::fixed_string("{{age | mul(2)}}")>(User{"Alice", 25});
// r6 == "50"

auto r7 = injamm::render<injamm::fixed_string("{{age | div(3)}}")>(User{"Alice", 25});
// r7 == "8"  (切捨て除算)

// フィルターチェーンで演算を連結
auto r8 = injamm::render<injamm::fixed_string("{{age | add(5) | mul(2)}}")>(User{"Alice", 25});
// r8 == "60"  ((25+5)*2)
```

---

## 14. 浮動小数点フィルター

| フィルター     | 説明                  | 入力      | 出力   |
| -------------- | --------------------- | --------- | ------ |
| `precision(n)` | 小数点以下 n 桁に丸め | `3.14159` | `3.14` |
| `round` / `round(n)` | 最近接丸め（n 桁、省略時 0 桁で整数） | `3.14159` | `3` / `3.14` (`round(2)`) |

```cpp
struct FloatData { double value; };
template <> struct glz::meta<FloatData> {
  static constexpr auto value = glz::object("value", &FloatData::value);
};

auto r = injamm::render<injamm::fixed_string("{{value | precision(2)}}")>(
  FloatData{3.14159});
// r == "3.14"
```

---

## 15. フィルターチェーン

複数のフィルターを `|` で連結できます。左から右に順に適用されます。

```cpp
// 文字列フィルターチェーン
auto bc = injamm::engine<User>("{{name | trim | upper}}");
bc.render(User{"  hello  ", 0});  // r == "HELLO"

// 文字列 + パディング
bc = injamm::engine<User>("{{name | left(10) | upper}}");
bc.render(User{"hi", 0});          // r == "HI        "

// 整数フィルターチェーン
bc = injamm::engine<User>("{{age | abs | numify}}");
bc.render(User{"Alice", -1234567});// r == "1,234,567"

// if + フィルターチェーン
auto r = injamm::render<injamm::fixed_string(
  "{{#if age | mod(4) | ne(0)}}not_divisible_by_4{{/if}}")>(User{"Alice", 10});
// r == "not_divisible_by_4"
```

1つのプレースホルダに適用できるフィルターは最大 **4 つ**、1つのセクションに適用できるセクションフィルタも最大 **4 つ**です。

コンパイラは意味を変えずにフィルタチェーンを簡約・結合します（例: `upper | lower → lower`、`ltrim | rtrim → trim`、`left(10) | upper → upper | left(10)`、`trim | left(n) → trim_left`、`numify | precision(p) → numify_precision`）。`trim_left` / `numify_precision` はコンパイラ内部専用の結合 kind で、テンプレートに直接書くと `unknown_filter` になります。最大フィルタ数の判定は最適化前のパース時に行われます。

---

## 16. std::map 反復

`std::map` をセクションとして反復できます。キーは `{{loop.key}}`、値はフィールド名または `{{this}}` でアクセスします。

```cpp
struct MapData {
  std::map<std::string, int> values{{"x", 10}, {"y", 20}};
};

auto r = injamm::render<injamm::fixed_string(
  "{{#values}}{{loop.key}}={{this}} {{/values}}")>(MapData{});
// r == "x=10 y=20 "
```

構造体の値を持つマップ:

```cpp
struct Item { std::string name; int score{}; };
struct MapStructData {
  std::map<std::string, Item> items{{"a", {"Alice", 95}}, {"b", {"Bob", 87}}};
};

auto r = injamm::render<injamm::fixed_string(
  "{{#items}}{{loop.key}}:{{name}}={{score}} {{/items}}")>(MapStructData{});
// r == "a:Alice=95 b:Bob=87 "
```

マップが空の場合はセクションは描画されず、逆セクションが描画されます。

`std::unordered_map` も同様に反復可能です（順序は不定）。

---

## 17. 構造体フィールド反復

Glaze リフレクションにより、構造体のフィールドをマップのように反復できます。

```cpp
struct Config {
  std::string host{"localhost"};
  int port{8080};
};

auto r = injamm::render<injamm::fixed_string(
  "{{#config}}{{loop.key}}={{this}};{{/config}}")>(Config{});
// r == "host=localhost;port=8080;"
```

- `loop.key` は各フィールド名、`loop.index` / `loop.size` はフィルタ適用後の列挙位置 / 件数です。`continue` / `break` とセクションフィルタ（`take` / `skip` / `take_last` / `skip_last` / `reverse` / `join` 等）を利用でき、VM / NTTP / AOT で同一の結果になります（AOT の `loop.key` は上記ループ変数の制約どおり未対応）。
- フィールドを持たない reflectable struct `cfg` はセクション本体・`else` のどちらも実行せず何も出力しません。真偽判定は既存仕様として `{{#if cfg}}` では偽、逆セクション `{{^cfg}}` でも偽（空でない扱いのため `else` 側へ分岐）になります（VM / NTTP / AOT 共通）。
- `begin()` / `end()` を持つ iterable かつ reflectable な型は、構造体フィールドではなく iterable の要素を反復対象とします（VM / NTTP / AOT 共通）。`vector_like` / `map_like` / `set_like` に該当する場合は `#if` の真偽もコンテナとして評価されます。
- AOT の `value_empty` は Glaze 有効/無効にかかわらずアグリゲート構造体を非空として扱い、Glaze 有効時は明示 `glz::meta` を持つ非アグリゲートの reflectable 構造体も非空とします（reflectable でないアグリゲート構造体も `{{^x}}` は描画されません）。

---

## 18. `bind()` で複数コンテキストを束ねる

`injamm::bind<Names...>(values...)` を使うと、独立した値やコンテナを 1 つのレンダリングコンテキストとして扱えます。`render`（NTTP）で特に便利です。

```cpp
std::vector<User> users{{"Alice", 30, true}, {"Bob", 25, false}};
std::string title = "Members";

auto ctx = injamm::bind<"title", "users">(title, users);
auto r = injamm::render<injamm::fixed_string(
  "{{title}}: {{#users}}{{name}} {{/users}}")>(ctx);
// r == "Members: Alice Bob "
```

単一の値なら `bind(value)` で `"_"` 名が自動的に付きます。

```cpp
auto r = injamm::render<injamm::fixed_string("Got {{_}}")>(injamm::bind(42));
// r == "Got 42"
```

---

## 19. Template Partials（`engine<T>` / NTTP `render` 両対応）

同一テンプレート内で名前付きの再利用可能な断片（partial）を定義できます。
`render(data, "partial_name")` / `render_partial<tmpl>(data, "name")` で特定の partial だけを選択的にレンダリングすることも可能です（HTMX 等の部分更新に有用）。`engine<T>` と NTTP `render` の両方で `{{#partialdef}}` / `{{#partial}}` が使用できます。

partial の本体は **プリコンパイル方式**で保持されるため、呼び出しのたびに再コンパイルは発生しません。

### 19.1 定義と呼び出し

`{{#partialdef name}}...{{/partialdef}}` で定義し、`{{#partial name}}` で呼び出します。

```cpp
struct Data {
  std::string title;
  std::string name;
  std::vector<std::string> items;
};

auto bc = injamm::engine<Data>(R"(
<h1>{{title}}</h1>
{{#partialdef sidebar}}
<div class="sidebar">
  <h3>{{name}}'s items</h3>
  <ul>{{#items}}<li>{{this}}</li>{{/items}}</ul>
</div>
{{/partialdef}}
<main>
  {{#partial sidebar}}
  {{#partial sidebar}}
</main>
)");

auto r = bc.render(data);
// r == "<h1>Members</h1>\n... (両方の sidebar が描画される)"
```

### 19.2 複数回呼び出し

同じ partial を同一テンプレート内で何度でも呼び出せます。呼び出しのたびに現在のコンテキストで評価されます。

```cpp
struct User { std::string name; int age; };
auto eng = injamm::engine<User>(
  "{{#partialdef card}}{{name}}({{age}}){{/partialdef}}"
  "{{#partial card}} {{#partial card}} {{#partial card}}");
auto r = eng.render(User{"Alice", 30});
// r == "Alice(30) Alice(30) Alice(30)"
```

### 19.3 ループ内での使用

セクション（ループ）内で partial を呼び出すと、現在のループ要素をコンテキストとして描画されます。
partial 本体の通常参照、ドットパス、フィルタ、条件、比較は、まず現在の要素から解決し、
要素に存在しない場合はルートコンテキストへフォールバックします。
`{{root.field}}` だけは常にルートコンテキストを参照します。
この規則は VM・NTTP・AOT のいずれにも適用され、単純な変数だけの partial も
同じ順序で解決されます。

```cpp
struct Data { std::vector<User> users; };
auto eng = injamm::engine<Data>(
  "{{#partialdef card}}{{name}}({{age}})/{{/partialdef}}"
  "{{#users}}{{#partial card}}{{/users}}");
auto r = eng.render(Data{{{"Bob", 25}, {"Charlie", 35}}});
// r == "Bob(25)/Charlie(35)/"
```

### 19.4 前方参照

partial の定義より前の位置で呼び出せます（前方参照可能）。

```cpp
auto eng = injamm::engine<User>(
  "before {{#partial info}} after"
  "{{#partialdef info}}{{name}}({{age}}){{/partialdef}}");
auto r = eng.render(User{"Bob", 25});
// r == "before Bob(25) after"
```

### 19.5 入れ子 partial

partial の中から別の partial を呼び出せます。

```cpp
struct Data { std::vector<User> users; };
auto eng = injamm::engine<Data>(
  "{{#partialdef name}}{{name}}{{/partialdef}}"
  "{{#partialdef card}}{{#partial name}}({{age}})/{{/partialdef}}"
  "{{#users}}{{#partial card}}{{/users}}");
auto r = eng.render(Data{{{"Bob", 25}, {"Charlie", 35}}});
// r == "Bob(25)/Charlie(35)/"
```

### 19.6 部分レンダリング

`engine.render(data, "partial_name")` でテンプレート全体ではなく、特定の partial のみをレンダリングできます。

```cpp
auto eng = injamm::engine<User>(
  "{{#partialdef sidebar}}{{name}}'s page{{/partialdef}}"
  "full: {{#partial sidebar}}|end");
auto full = eng.render(User{"Dave", 40});
// full == "full: Dave's page|end"

auto side = eng.render(User{"Dave", 40}, "sidebar");
// side == "Dave's page"
```

存在しない partial 名を指定すると `unknown_key` エラーを返します。

### 19.7 外部レジストリからのインクルード（`{{> name}}`）

`{{> name}}` はテンプレート文字列の**外部**から注入した partial をインライン展開します。
`engine<T>` のコンストラクタに `std::vector<partial_entry>` を渡し、`make_partial<T>`
でエントリを組み立てます。呼び出し元のコンテキストを継承して描画されます（Mustache 互換）。

```cpp
struct Data { std::string title; std::string name; };
template <> struct glz::meta<Data> {
  using T = Data;
  static constexpr auto value = object(&T::title, &T::name);
};

Data data{"Members", "Alice"};
auto eng = injamm::engine<Data>{
  "{{> header}} {{name}}",
  {injamm::make_partial<Data>("header", "<h1>{{title}}</h1>")}
};
// eng.render(data) == "<h1>Members</h1> Alice"
```

- `make_partial<T>(name, body)` は partial 本文をプリコンパイルして `partial_entry` を返します。
- 存在しない名前を `{{> }}` で指定すると `unknown_key` エラーを返します。
- 同一テンプレート内の `{{#partialdef}}` と併用できます。両者とも `partial_entries` に格納されます。
- テンプレート内の `{{> }}` は構築時に解決されるため、partial は engine 構築**前**に登録済みでなければなりません。

### 19.8 修飾子 `now` / `local`

`{{#partialdef name now}}` は定義と同時にその場で展開し、後で `{{#partial name}}` で再利用も可能です。
`{{#partialdef name local}}` はその場でのみ展開し、名前検索では参照不可（外部から `{{#partial name}}`、`{{> name}}`、`render(data,"name")` / AOT の `render_partial<"name">` で呼べない）です。同名の非 `local` partial や外部 partial が共存する場合は、名前検索は非 `local` の先頭一致エントリを解決し、`local` 定義位置の即時展開はその `local` 本体を解決します。両者は併用可（`now local` 順不同）。

```cpp
auto eng = injamm::engine<User>("|{{#partialdef greeting now}}Hi {{name}}{{/partialdef}}|");
eng.render(User{"Alice",30}); // → "|Hi Alice|"
auto eng2 = injamm::engine<User>("|{{#partialdef greeting local}}Hi {{name}}{{/partialdef}}|");
eng2.render(User{"Alice",30}); // → "|Hi Alice|" だが {{#partial greeting}} は unknown_key
```

### 19.9 制限

- ファイルインクルード（`{% include %}`）には対応していません
- partial の循環参照（`a` が `b` を、`b` が `a` を呼ぶ等）は VM / NTTP ともコンパイル時に `syntax_error`（"circular partial reference"）になります。`{{#partial}}` / `{{> }}`（`{{>a}}` の空白なしを含む）/ `{{#partiallocal}}` のいずれの形式も検出します。再帰 partial（ツリー描画等）はサポートしていません

---

## 20. partial / include（NTTP render 専用）

NTTP `render` でも `{{> name}}` を利用できます。外部 partial はテンプレート引数に渡す
`ct_partials<"name", "body", ...>` レジストリで与えます（`§19.7` の CT 版）。同一の
`ct_partials` 型を複数の `render` 呼び出しに共有できます。
テンプレート内で定義されていない `{{> name}}` はコンパイル時に `unknown_key`
（`custom_error_message` に名前）になります。

```cpp
struct User { std::string name; int age; };
template <> struct glz::meta<User> {
  using T = User;
  static constexpr auto value = object(&T::name, &T::age);
};

using Reg = injamm::ct_partials<
  "header", "<h1>{{name}}</h1>",
  "footer", "<footer>{{name}}</footer>"
>;

auto r = injamm::render<
  "{{> header}} {{name}} {{> footer}}",
  Reg
>(User{"Alice", 30});
// r == "<h1>Alice</h1> Alice <footer>Alice</footer>"
```

名前付き partial のみを単体レンダリングする `render_partial` も同様にレジストリを渡せます。

```cpp
auto side = injamm::render_partial<
  "{{> header}}",
  Reg
>(User{"Dave", 40}, "header");
// side == "<h1>Dave</h1>"
```

- 存在しない名前を `{{> }}` で指定すると `unknown_key` エラーを返します。
- 同一テンプレート内の `{{#partialdef}}` と併用できます。
- runtime `engine<T>` の `{{> name}}` は `§19.7` の外部レジストリ経由です。

---

## エラーコード

| 値  | 名前               | 意味                       |
| --- | ------------------ | -------------------------- |
| 0   | `none`             | エラーなし                 |
| 1   | `no_read_input`    | 入力が空                   |
| 2   | `unexpected_end`   | 予期しないテンプレート終端 |
| 3   | `unknown_key`      | 不明なキー                 |
| 4   | `syntax_error`     | 構文エラー                 |
| 5   | `type_mismatch`    | 型不一致                   |
| 6   | `invalid_utf8`     | 不正な UTF-8（予約: 現行実装では未使用） |
| 7   | `unknown_filter`   | 不明なフィルター名（VM・NTTP 両方でエラー。未定義フィルタは無視されません）         |
| 8   | `division_by_zero` | 除数ゼロエラー             |
| 9   | `out_of_memory`    | メモリ不足                 |
| 10  | `invalid_format`   | 不正なフォーマット文字列   |

実行時無例外保証: 例外ありビルドでは公開 render 経路から例外は漏出しません。OOM は `out_of_memory`、不正フォーマットは `invalid_format` を `expected` で返します（`bc_execute` / `bc_execute_into` / `bc_execute_into_sink` の境界 `try/catch` に集約）。ホットパスは直接追記のままです。`-fno-exceptions` ビルドでは真の OOM は trap に劣化します。出力バッファは実行時に伸長するため、推定容量を超える出力も正しく描画されます。

---

## API クイックリファレンス

```cpp
// NTTP コンパイル時レンダリング（推奨）
constexpr auto kTmpl = injamm::fixed_string("Hello {{name}}!");
auto r = injamm::render<kTmpl>(User{"Bob"});

// @var 定数置換付き NTTP
auto r2 = injamm::render<"{{@var(f)}} | upper", "f", "name">(User{"alice"});

// バイトコード VM（テンプレートが動的な場合）
auto bc = injamm::engine<User>("{{name}} ({{age}})");
auto r3 = bc.render(User{"Alice", 30});

// @var 定数置換付き engine
std::map<std::string, std::string, std::less<>> c{{"f", "name"}};
auto bc2 = injamm::engine<User>("{{@var(f)}}", c);

// trim_blocks / lstrip_blocks
auto bc3 = injamm::engine<User>("a\n{{name}}\nb", true, false);
```

## 実行限界（DoS 対策）

- ネスト深さ: 256
- instruction/literal/var ref 数: 各 1,048,576
- partial 数: 1,024（読み込み再帰深さ 64）
- 文字列 `repeat`: 最大 10,000 回
- `indent` 幅: 最大 1,000
- `left` / `right` / `center` / `pad` / `zerofill` 幅: 最大 100,000（超過はクランプ）
- `round` / `precision` 精度: 最大 30（超過はクランプ）
- `format` の幅・精度: 最大 65,535（std::format 実装の上限。超過は `invalid_format` エラー）
- `-fno-exceptions` ビルドでは中間 OOM が trap に劣化する
