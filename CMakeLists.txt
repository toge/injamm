cmake_minimum_required(VERSION 3.30)
project(injamm LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)

# ---- オプション ----
# 例外は既定で有効。wasip1 ビルド時はユーザーが -fno-exceptions を直接指定する。
# (frozenchars と同様の方針: ライブラリは例外なしでも動作するが、オプションは不要)
option(ENABLE_THREADED_DISPATCH "GCC computed goto dispatch (GCC only)" ON)
option(BUILD_TEST "Build tests" ON)
option(BUILD_EXAMPLE "Build examples" ON)
option(BUILD_FUZZ "Build fuzz targets (requires -fsanitize=fuzzer)" OFF)
option(ENABLE_ENUM "Enable enchantum-based enum string conversion" ON)
option(BUILD_UTIL "Build CLI utilities" OFF)
# Apple Clang の libc++ は std::vformat("{:05}", ...) 等の 0 flag を
# 正しくパースできない既知の不具合がある。fmt を使うことで回避する。
if(CMAKE_CXX_COMPILER_ID STREQUAL "AppleClang")
  set(_USE_FMT_DEFAULT ON)
else()
  set(_USE_FMT_DEFAULT OFF)
endif()
option(USE_FMT "Use fmt instead of std::vformat for format filter (workaround for libc++ bugs)" ${_USE_FMT_DEFAULT})


# ---- 依存 ----
find_package(glaze CONFIG REQUIRED)
if(USE_FMT)
  find_package(fmt CONFIG REQUIRED)
endif()

if(ENABLE_ENUM)
  find_package(enchantum CONFIG REQUIRED)
endif()

# ---- ライブラリ定義 ----
add_library(injamm INTERFACE)
add_library(injamm::injamm ALIAS injamm)

target_include_directories(injamm INTERFACE
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
  $<INSTALL_INTERFACE:include>
)
if(ENABLE_ENUM)
  target_link_libraries(injamm INTERFACE glaze::glaze enchantum::enchantum)
else()
  target_compile_definitions(injamm INTERFACE INJAMM_NO_ENUM_REGISTRY)
  target_link_libraries(injamm INTERFACE glaze::glaze)
endif()
if(USE_FMT)
  target_link_libraries(injamm INTERFACE fmt::fmt)
  target_compile_definitions(injamm INTERFACE INJAMM_USE_FMT)
endif()
target_compile_features(injamm INTERFACE cxx_std_23)

# GCC スレッデッドディスパッチ制御
# ヘッダ側でも自動有効化されるが、CMake から明示的に制御できるよう残す。
# ENABLE_THREADED_DISPATCH=OFF にすると INJAMM_NO_THREADED_DISPATCH を定義して無効化する。
if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
  if(NOT ENABLE_THREADED_DISPATCH)
    target_compile_definitions(injamm INTERFACE INJAMM_NO_THREADED_DISPATCH)
  endif()
else()
  # Clang/MSVC: computed goto 非対応のため switch fallback を使用
  target_compile_definitions(injamm INTERFACE INJAMM_NO_THREADED_DISPATCH)
endif()

# ---- Install ----
include(GNUInstallDirs)

install(
  DIRECTORY include/
  DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
  FILES_MATCHING PATTERN "*.hpp"
)

install(
  TARGETS injamm
  EXPORT injammTargets
  INCLUDES DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
)

install(
  EXPORT injammTargets
  FILE injammTargets.cmake
  NAMESPACE injamm::
  DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/injamm
)

include(CMakePackageConfigHelpers)
configure_package_config_file(
  ${CMAKE_CURRENT_SOURCE_DIR}/cmake/injammConfig.cmake.in
  ${CMAKE_CURRENT_BINARY_DIR}/injammConfig.cmake
  INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/injamm
)
install(
  FILES ${CMAKE_CURRENT_BINARY_DIR}/injammConfig.cmake
  DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/injamm
)

# ---- WASI: ctest が .wasm を直接実行できないため wasmtime 経由にする ----
if(CMAKE_SYSTEM_NAME STREQUAL "WASI")
  find_program(WASMTIME_EXECUTABLE wasmtime HINTS "$ENV{HOME}/.wasmtime/bin")
  if(WASMTIME_EXECUTABLE)
    set(CMAKE_CROSSCOMPILING_EMULATOR "${WASMTIME_EXECUTABLE};run")
  endif()
endif()

# ---- 例外なしスモークテスト ----
# ライブラリが -fno-exceptions でも動作することを検証する。
# wasip1 ビルド時はユーザーが -fno-exceptions を直接指定する（frozenchars と同様）。
# add_test を有効にするため enable_testing() は BUILD_TEST の外に置く
# （WASI は BUILD_TEST=OFF でも test_no_exceptions を ctest から実行する）。
enable_testing()
add_executable(test_no_exceptions tests/test_no_exceptions.cpp)
target_link_libraries(test_no_exceptions PRIVATE injamm)
target_include_directories(test_no_exceptions PRIVATE include)
target_compile_features(test_no_exceptions PRIVATE cxx_std_23)
target_compile_options(test_no_exceptions PRIVATE $<$<NOT:$<CXX_COMPILER_ID:MSVC>>:-fno-exceptions>)
add_test(NAME no_exceptions_smoke COMMAND test_no_exceptions)

# ---- Tests & Examples ----
# WASI: Catch2 は例外が必須のため使用不可。vcpkg.json でも catch2 を
# `emscripten | !wasm32` に限定している。WASI ビルドは Catch2 不要の
# test_no_exceptions のみ実行する。
if(BUILD_TEST)
  # WASI では Catch2 テストをスキップし test_no_exceptions のみ使う。
  # (Catch2 は例外必須、vcpkg.json でも wasm32 を除外済み)
  if(CMAKE_SYSTEM_NAME STREQUAL "WASI")
    message(STATUS "WASI: skipping Catch2 tests (use test_no_exceptions)")
  elseif(EMSCRIPTEN)
    # Emscripten: vcpkg がインストールした Catch2 静的ライブラリは
    # -sNO_DISABLE_EXCEPTION_CATCHING なしでコンパイルされているため、
    # Catch2 の例外翻訳関数が正しく動作しない。
    # ここでは Catch2 ソースをアマルガメーションファイル経由で再コンパイルする。
    include(FetchContent)
    FetchContent_Declare(
      catch2_emscripten
      GIT_REPOSITORY https://github.com/catchorg/Catch2.git
      GIT_TAG v3.15.1
      GIT_SHALLOW TRUE
      SOURCE_DIR ${CMAKE_CURRENT_BINARY_DIR}/catch2_emscripten-src
    )
    cmake_policy(SET CMP0169 OLD)
    FetchContent_GetProperties(catch2_emscripten)
    if(NOT catch2_emscripten_POPULATED)
      FetchContent_Populate(catch2_emscripten)
    endif()
    cmake_policy(SET CMP0169 NEW)
    add_library(catch2_emscripten_core STATIC
      "${catch2_emscripten_SOURCE_DIR}/extras/catch_amalgamated.cpp"
    )
    target_include_directories(catch2_emscripten_core
      BEFORE PUBLIC
        "${catch2_emscripten_SOURCE_DIR}/extras"
    )
    target_compile_options(catch2_emscripten_core
      PRIVATE "-sNO_DISABLE_EXCEPTION_CATCHING"
    )
    target_compile_features(catch2_emscripten_core PRIVATE cxx_std_17)
    target_link_options(catch2_emscripten_core
      INTERFACE "-sNO_DISABLE_EXCEPTION_CATCHING"
    )
    set(_catch2_targets catch2_emscripten_core)
    set(_need_custom_main TRUE)
  else()
    find_package(Catch2 CONFIG REQUIRED)
    set(_catch2_targets Catch2::Catch2 Catch2::Catch2WithMain)
    set(_need_custom_main FALSE)
  endif()

  if(NOT CMAKE_SYSTEM_NAME STREQUAL "WASI")
    # test_injamm*.cpp は 1 TU のコンパイラメモリが大きく（GCC -O0 で 15GB 超）、
    # 16GB の CI ランナーで OOM するため、後半を複数 TU に分割する（fixture は共有ヘッダへ）。
    # さらに単一バイナリへ全 TU をリンクすると GCC ASan (-O0) で x86_64 small code model
    # (2GB R_X86_64_PC32) 上限を超過するため、ランタイム系・NTTP 系・メタ系で実行ファイルを分割する。
    function(injamm_add_catch2_test target_name)
      add_executable(${target_name} ${ARGN})
      if(_need_custom_main)
        target_sources(${target_name} PRIVATE tests/em_catch2_main.cpp)
      endif()
      target_link_libraries(${target_name} PRIVATE injamm ${_catch2_targets})
      target_include_directories(${target_name} PRIVATE include)
      target_compile_features(${target_name} PRIVATE cxx_std_23)
      if(EMSCRIPTEN)
        target_compile_options(${target_name} PRIVATE "-sNO_DISABLE_EXCEPTION_CATCHING")
        # テストバイナリのヒープ使用量が既定 INITIAL_HEAP (16MB) を超え起動直後に Aborted(OOM) になるため、メモリ成長を許可する。
        target_link_options(${target_name} PRIVATE "-sALLOW_MEMORY_GROWTH=1")
      endif()
      add_test(NAME ${target_name} COMMAND ${target_name})
    endfunction()

    injamm_add_catch2_test(injamm_tests
      tests/test_injamm.cpp
      tests/test_injamm_part2a.cpp
      tests/test_injamm_part2b.cpp
      tests/test_injamm_part2c.cpp
      tests/test_injamm_part2d.cpp
      tests/test_injamm_part2e.cpp
      tests/test_injamm_part2f.cpp
      tests/test_injamm_part2g.cpp
      tests/test_injamm_if_filter_negation.cpp
      tests/test_injamm_nested_forward_iterable.cpp
      tests/test_injamm_proxy_vec.cpp
      tests/test_injamm_single_pass.cpp
      tests/test_injamm_ja.cpp
      tests/test_injamm_tla_counterexample.cpp
      tests/test_noexcept.cpp
    )

    injamm_add_catch2_test(injamm_ct_tests
      tests/test_injamm_ct.cpp
      tests/test_injamm_ct_part2a.cpp
      tests/test_injamm_ct_part2b.cpp
      tests/test_injamm_ct_subnormal.cpp
      tests/test_injamm_ct_pool_expansion.cpp
      tests/test_injamm_ct_comment_parity.cpp
      tests/test_ct_overload.cpp
      tests/test_ct_exec_crosscheck.cpp
    )

    # Optional: FrozenString NTTP tests (frozenchars header-only library)
    # Clang 互換性問題があるため非 GCC コンパイラではスキップ
    if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
      find_package(frozenchars CONFIG QUIET)
      if(frozenchars_FOUND)
        target_link_libraries(injamm_ct_tests PRIVATE frozenchars::frozenchars)
        target_compile_definitions(injamm_ct_tests PRIVATE INJAMM_HAS_FROZENCHARS=1)
      endif()
    endif()

    injamm_add_catch2_test(injamm_meta_tests
      tests/test_injamm_meta.cpp
    )
  endif()
endif()

if(BUILD_EXAMPLE)
  add_executable(injamm_example
    examples/example.cpp
  )
  target_link_libraries(injamm_example PRIVATE injamm)
  target_include_directories(injamm_example PRIVATE include)
  target_compile_features(injamm_example PRIVATE cxx_std_23)

  add_executable(injamm_example_zip
    examples/example_zip.cpp
  )
  target_link_libraries(injamm_example_zip PRIVATE injamm)
  target_include_directories(injamm_example_zip PRIVATE include)
  target_compile_features(injamm_example_zip PRIVATE cxx_std_23)

  add_executable(injamm_benchmark
    examples/benchmark.cpp
  )
  target_link_libraries(injamm_benchmark PRIVATE injamm)
  target_include_directories(injamm_benchmark PRIVATE include)
  target_compile_features(injamm_benchmark PRIVATE cxx_std_23)
  if((CMAKE_CXX_COMPILER_ID STREQUAL "GNU" OR CMAKE_CXX_COMPILER_ID MATCHES "Clang") AND NOT CMAKE_SYSTEM_NAME MATCHES "WASI|Emscripten")
    target_compile_options(injamm_benchmark PRIVATE -march=native)
  endif()

  add_executable(injamm_codegen_bench
    examples/codegen_bench/bench_codegen.cpp
  )
  target_link_libraries(injamm_codegen_bench PRIVATE injamm)
  target_include_directories(injamm_codegen_bench PRIVATE include examples/codegen_bench)
  target_compile_features(injamm_codegen_bench PRIVATE cxx_std_23)
  if((CMAKE_CXX_COMPILER_ID STREQUAL "GNU" OR CMAKE_CXX_COMPILER_ID MATCHES "Clang") AND NOT CMAKE_SYSTEM_NAME MATCHES "WASI|Emscripten")
    target_compile_options(injamm_codegen_bench PRIVATE -march=native)
  endif()

  # WASI サーバサイド描画デモ: argv テンプレートを実行時コンパイル→描画 (wasmtime で実行)
  if(CMAKE_SYSTEM_NAME STREQUAL "WASI")
    add_executable(injamm_wasi_render
      examples/wasi_render.cpp
    )
    target_link_libraries(injamm_wasi_render PRIVATE injamm)
    target_include_directories(injamm_wasi_render PRIVATE include)
    target_compile_features(injamm_wasi_render PRIVATE cxx_std_23)
  endif()
endif()

# ---- Fuzz targets ----
if(BUILD_FUZZ)
  add_executable(injamm_fuzz fuzz/injamm_fuzz.cpp)
  target_link_libraries(injamm_fuzz PRIVATE injamm)
  target_include_directories(injamm_fuzz PRIVATE include)
  target_compile_features(injamm_fuzz PRIVATE cxx_std_23)
  # Clang: libFuzzer; GCC: standalone mode (iterate over file arguments)
  if(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    target_compile_options(injamm_fuzz PRIVATE -fsanitize=fuzzer -fno-sanitize-recover=all)
    target_link_options(injamm_fuzz PRIVATE -fsanitize=fuzzer)
    if(CMAKE_CXX_COMPILER_ID STREQUAL "AppleClang")
      target_link_libraries(injamm_fuzz PRIVATE -framework CoreFoundation)
    endif()
  else()
    target_compile_definitions(injamm_fuzz PRIVATE INJAMM_FUZZ_STANDALONE)
  endif()
endif()

# テンプレート→バイトコード変換 CLI ツール
if(BUILD_UTIL)
  add_executable(injamm_bc
    util/injamm_bc.cpp
  )
  target_link_libraries(injamm_bc PRIVATE injamm)
  target_include_directories(injamm_bc PRIVATE include)
  target_compile_features(injamm_bc PRIVATE cxx_std_23)

  # バイトコード→C++ コードジェネレーター（glaze 非依存）
  add_executable(injamm_codegen
    util/injamm_codegen.cpp
  )
  target_link_libraries(injamm_codegen PRIVATE injamm)
  target_include_directories(injamm_codegen PRIVATE include)
  target_compile_features(injamm_codegen PRIVATE cxx_std_23)
  if(MSVC)
    target_compile_options(injamm_codegen PRIVATE /utf-8)
  endif()

  # codegen 動作テスト
  if(BUILD_TEST)
    add_executable(test_codegen
      test_codegen/test_codegen.cpp
    )
    target_link_libraries(test_codegen PRIVATE injamm)
    target_include_directories(test_codegen PRIVATE include test_codegen)
    target_compile_features(test_codegen PRIVATE cxx_std_23)
    if(MSVC)
      target_compile_options(test_codegen PRIVATE /utf-8)
    endif()
    add_test(NAME codegen_test COMMAND test_codegen)


    add_executable(test_ct_if
      util/test_ct_if.cpp
    )
    target_link_libraries(test_ct_if PRIVATE injamm)
    target_include_directories(test_ct_if PRIVATE include)
    target_compile_features(test_ct_if PRIVATE cxx_std_23)
    if(MSVC)
      target_compile_options(test_ct_if PRIVATE /utf-8)
    endif()
    add_test(NAME ct_if_test COMMAND test_ct_if)

    add_executable(test_codegen_ext
      test_codegen/test_codegen_extended.cpp
    )
    target_link_libraries(test_codegen_ext PRIVATE injamm)
    target_include_directories(test_codegen_ext PRIVATE include test_codegen)
    target_compile_features(test_codegen_ext PRIVATE cxx_std_23)
    if(MSVC)
      target_compile_options(test_codegen_ext PRIVATE /utf-8)
    endif()
    add_test(NAME codegen_ext_test COMMAND test_codegen_ext)

    add_executable(test_codegen_nosimd
      test_codegen/test_codegen_nosimd.cpp
    )
    target_link_libraries(test_codegen_nosimd PRIVATE injamm)
    target_include_directories(test_codegen_nosimd PRIVATE include test_codegen)
    target_compile_features(test_codegen_nosimd PRIVATE cxx_std_23)
    if(MSVC)
      target_compile_options(test_codegen_nosimd PRIVATE /utf-8)
    endif()
    add_test(NAME codegen_nosimd_test COMMAND test_codegen_nosimd)

    # AVX2 有効ビルド専用の 1 パス cased 変換 32B 境界テスト（x86 ホストのみ）
    if(NOT CMAKE_CROSSCOMPILING AND CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|AMD64|amd64|i[3-6]86)$" AND
       (CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang" OR MSVC))
      add_executable(test_codegen_avx2
        test_codegen/test_codegen_avx2.cpp
      )
      target_link_libraries(test_codegen_avx2 PRIVATE injamm)
      target_include_directories(test_codegen_avx2 PRIVATE include test_codegen)
      target_compile_features(test_codegen_avx2 PRIVATE cxx_std_23)
      if(MSVC)
        target_compile_options(test_codegen_avx2 PRIVATE /arch:AVX2 /utf-8)
      elseif(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
        target_compile_options(test_codegen_avx2 PRIVATE -mavx2 -Wall -Wextra -Werror
          -Wno-unused-parameter -Wno-unused-but-set-variable -Wno-missing-field-initializers)
      endif()
      add_test(NAME codegen_avx2_test COMMAND test_codegen_avx2)
    endif()

    add_executable(test_codegen_badbc
      test_codegen/test_codegen_badbc.cpp
    )
    target_link_libraries(test_codegen_badbc PRIVATE injamm)
    target_include_directories(test_codegen_badbc PRIVATE include)
    target_compile_features(test_codegen_badbc PRIVATE cxx_std_23)
    if(MSVC)
      target_compile_options(test_codegen_badbc PRIVATE /utf-8)
    endif()
    add_test(NAME codegen_badbc_test COMMAND test_codegen_badbc $<TARGET_FILE:injamm_codegen>)

    # codegen ライブテスト: 各ケースのヘッダをビルド時に injamm_codegen で生成し、
    # コンパイル（生成ヘッダが壊れていればビルドが失敗する）・実行して VM と比較する。
    # 同梱 render*.hpp をリンクするだけの test_codegen では検出できない回帰を拾う。
    set(CG_LIVE_DIR ${CMAKE_CURRENT_BINARY_DIR}/codegen_cases)
    file(MAKE_DIRECTORY ${CG_LIVE_DIR})
    function(add_codegen_case name tmpl)
      set(out ${CG_LIVE_DIR}/case_${name}.hpp)
      set(type CaseData)
      if(ARGC GREATER 2)
        set(type ${ARGV2})
      endif()
      add_custom_command(OUTPUT ${out}
        COMMAND $<TARGET_FILE:injamm_codegen> -e "${tmpl}" -t ${type} -p case_${name} -n generated -o ${out}
        DEPENDS injamm_codegen
        VERBATIM)
      set(CG_LIVE_HEADERS ${CG_LIVE_HEADERS} ${out} PARENT_SCOPE)
    endfunction()
    add_codegen_case(inv_bool            "{{^active}}x{{/active}}")
    add_codegen_case(inv_int             "{{^age}}zero{{/age}}")
    add_codegen_case(inv_opt             "{{^opt}}none{{/opt}}")
    add_codegen_case(inv_container       "{{^items}}E{{/items}}")
    add_codegen_case(inv_loop_rootkey    "{{#items}}{{^active}}x{{/active}}{{/items}}")
    add_codegen_case(inv_loop_elemkey    "{{#items}}{{^on}}y{{/on}}{{/items}}")
    add_codegen_case(inv_else            "{{^active}}off{{else}}on{{/active}}")
    add_codegen_case(sec_else_container  "{{#items}}{{name}}{{else}}empty{{/items}}")
    add_codegen_case(sec_else_scalar     "{{#active}}Y{{else}}N{{/active}}")
    add_codegen_case(sec_else_int        "{{#age}}N{{else}}Z{{/age}}")
    add_codegen_case(sec_else_in_loop    "{{#items}}{{#on}}T{{else}}F{{/on}}{{/items}}")
    add_codegen_case(sec_else_if_break   "{{#active}}A{{else}}{{#if qty}}{{#break}}{{/if}}B{{/active}}TAIL")
    add_codegen_case(sec_else_nested     "{{#active}}A{{else}}{{#items}}{{name}}{{/items}}B{{/active}}TAIL")
    add_codegen_case(opt_section         "{{#opt}}[{{this}}]{{/opt}}")
    add_codegen_case(opt_else            "{{#opt}}[{{this}}]{{else}}none{{/opt}}")
    add_codegen_case(at_else             "{{#items}}{{#loop.is_first}}F{{/loop.is_first}}{{else}}E{{/items}}")
    add_codegen_case(take_else           "{{#items | take(1)}}{{name}}{{else}}E{{/items}}")
    add_codegen_case(string_section       "{{#items}}{{#name}}[{{name}}]{{/name}}{{/items}}")
    add_codegen_case(string_this_section  "{{#items}}{{#name}}[{{this}}]{{/name}}{{/items}}")
    add_codegen_case(string_view_scope    "{{#short_text}}[{{this}}|{{short_text}}]{{/short_text}}")
    add_codegen_case(string_filtered_section "{{#items}}{{#name | take(1)}}[{{this}}]{{/name}}{{/items}}")
    add_codegen_case(string_reverse_section "{{#items}}{{#name | reverse}}[{{name}}]{{/name}}{{/items}}")
    add_codegen_case(string_stride_section "{{#items}}{{#name | stride(1,1)}}[{{name}}]{{/name}}{{/items}}")
    add_codegen_case(string_index_section "{{#items}}{{#name}}{{loop.index}}:{{loop.index1}}:{{loop.is_first}}:{{loop.is_last}}:{{loop.size}}:{{this}}{{/name}}{{/items}}")
    add_codegen_case(string_at_section    "{{#items}}{{#name}}{{#loop.is_first}}F{{/loop.is_first}}{{^loop.is_last}}N{{/loop.is_last}}{{/name}}{{/items}}")
    add_codegen_case(string_view_section  "{{#short_text}}[{{this}}]{{/short_text}}")
    add_codegen_case(string_ptr_section   "{{#text_ptr}}[{{this}}|{{text_ptr}}]{{/text_ptr}}")
    add_codegen_case(json_optional        "{{{ptr|json}}}|{{{null_ptr|json}}}|{{{opt_ptr|json}}}|{{{opt_str|json}}}|{{{nums|json}}}" CaseJsonData)
    add_codegen_case(string_control_guard "{{#items}}{{#name}}{{#break}}{{name}}{{/name}}X{{/items}}")
    add_codegen_case(string_continue_guard "{{#items}}{{#name}}{{#continue}}{{name}}{{/name}}Y{{/items}}")
    add_codegen_case(string_take_control_guard "{{#items}}{{#name | take(1)}}{{#break}}{{name}}{{/name}}T{{/items}}")
    add_codegen_case(string_reverse_control_guard "{{#items}}{{#name | reverse}}{{#continue}}{{name}}{{/name}}R{{/items}}")
    add_codegen_case(string_stride_control_guard "{{#items}}{{#name | stride(1,1)}}{{#break}}{{name}}{{/name}}S{{/items}}")
    add_codegen_case(cmp_eq_var          "{{#if qty == limit}}Y{{else}}N{{/if}}")
    add_codegen_case(cmp_ne_var          "{{#if qty != limit}}Y{{else}}N{{/if}}")
    add_codegen_case(cmp_gt_literal      "{{#if qty > 2}}Y{{else}}N{{/if}}")
    add_codegen_case(cmp_gte_literal     "{{#if qty >= 3}}Y{{else}}N{{/if}}")
    add_codegen_case(cmp_lt_literal      "{{#if qty < 4}}Y{{else}}N{{/if}}")
    add_codegen_case(cmp_lte_literal     "{{#if qty <= 3}}Y{{else}}N{{/if}}")
    add_codegen_case(cmp_string_var      "{{#if name == alias}}Y{{else}}N{{/if}}")
    add_codegen_case(cmp_int_numeric_string "{{#if qty == numeric}}Y{{else}}N{{/if}}")
    # 区切り "|" は Windows cmd で引用符トグルによりパイプ演算子化し生成に失敗するためカンマを使う（パイプ区切り自体は VM/NTTP テストで検証）。
    add_codegen_case(join_comma_sep      "{{#tags | join(\",\")}}{{this}}{{/tags}}")
    add_codegen_case(join_continue_after_output
                                         "{{#tags | join(\", \")}}<{{this}}>{{#if loop.index == 1}}{{#continue}}{{/if}}{{/tags}}")
    add_codegen_case(size_filtered       "{{tags.size | add(10)}}")
    add_codegen_case(size_dotted_in_loop "{{#items}}{{profile.name.size}}{{/items}}")
    add_codegen_case(cmp_string_literal  "{{#if name == \"R\"}}Y{{else}}N{{/if}}")
    add_codegen_case(cmp_string_order_embedded "{{#if name < \"R==bc\"}}Y{{else}}N{{/if}}")
    add_codegen_case(cmp_string_order_var "{{#if name > alias}}G{{else}}L{{/if}}|{{#if alias < name}}A{{else}}B{{/if}}|{{#if name <= \"R\"}}L{{else}}G{{/if}}|{{#if name >= \"R\"}}G{{else}}L{{/if}}")
    add_codegen_case(cmp_string_embedded_true "{{#if name == \"R==bc\"}}1{{else}}0{{/if}}{{#if name != \"R==bc\"}}4{{else}}0{{/if}}{{#if name == \"root.R\"}}5{{else}}0{{/if}}")
    add_codegen_case(cmp_string_binding_order "{{#tags}}{{#if tags < \"t2\"}}Y{{else}}N{{/if}}{{/tags}}|{{#tags}}{{#items}}{{#if tags < \"t2\"}}Y{{else}}N{{/if}}{{/items}}{{/tags}}")
    add_codegen_case(cmp_empty_string    "{{#if name == \"\"}}Y{{else}}N{{/if}}")
    add_codegen_case(cmp_float_rhs       "{{#if ratio == 1.5}}Y{{else}}N{{/if}}")
    add_codegen_case(cmp_size_rhs        "{{#if qty == tags.size}}Y{{else}}N{{/if}}")
    add_codegen_case(bind_self           "{{#items}}[{{items}}]{{/items}}")
    add_codegen_case(bind_ancestor       "{{#tags}}{{#items}}<{{tags}}>{{/items}}{{/tags}}")
    add_codegen_case(size_root           "{{root.items.size}}{{#items}} {{root.items.size}}{{/items}}")
    add_codegen_case(root_paths          "{{#items}}{{root.items.size}}{{/items}}|{{root.items.size | add(10)}}|{{#items}}{{#if root.items.size == 2}}Y{{else}}N{{/if}}{{/items}}|{{#items}}{{#root.tags}}{{.}}{{/root.tags}}{{/items}}|{{#items}}{{root.name}}{{/items}}")
    add_codegen_case(root_placeholder    "{{root}}")
    add_codegen_case(constfold_mixed     "{{ \"3\" | add(1) | repeat(2) }}")
    add_codegen_case(filter_literal_format "{{ \"abc\" | format(\"5\") }}")
    add_codegen_case(filter_literal_json   "{{{ \"abc\" | json }}}")
    add_codegen_case(substr_one_arg      "{{profile.name | substr(2)}}")
    add_codegen_case(substr_huge_len     "{{profile.name | substr(1,2147483647)}}")
    add_codegen_case(substr_neg_len      "{{profile.name | substr(1, -1)}}")
    add_codegen_case(substr_zero_len     "{{profile.name | substr(0,0)}}")
    add_codegen_case(struct_section         "{{#sub}}Y{{/sub}}" CaseStructSectionData)
    add_codegen_case(struct_section_loop    "{{#sub}}{{loop.index}}Y{{/sub}}" CaseStructSectionData)
    add_codegen_case(struct_section_reverse "{{#sub | reverse}}{{this}}{{/sub}}" CaseStructSectionData)
    add_codegen_case(struct_section_join    "{{#sub | join(\",\")}}{{this}}{{/sub}}" CaseStructSectionData)
    add_codegen_case(struct_section_break   "{{#sub}}{{this}}{{#break}}{{/sub}}" CaseStructSectionData)
    add_codegen_case(reflect_struct_ops     "{{#sub}}{{loop.index}}/{{loop.size}}:{{this}};{{/sub}}|{{#sub | take(3) | skip(1)}}{{loop.index}}:{{this}},{{/sub}}|{{#sub | reverse | take(2)}}{{loop.index}}={{this}};{{/sub}}|{{#sub | take_last(2)}}{{loop.index}}:{{this}},{{/sub}}|{{#sub | skip_last(2)}}{{loop.index}}:{{this}},{{/sub}}")
    add_codegen_case(reflect_struct_control "{{#sub}}{{#if loop.index == 1}}{{#continue}}{{/if}}{{loop.index}},{{/sub}}|{{#sub | join(\",\")}}{{this}}{{/sub}}|{{#sub}}{{loop.index}}{{#if loop.index == 1}}{{#break}}{{/if}},{{/sub}}")
    add_codegen_case(reflect_empty_struct   "{{#empty}}X{{else}}E{{/empty}}|{{^empty}}I{{else}}N{{/empty}}|{{#if empty}}Y{{else}}N{{/if}}")
    add_codegen_case(iterable_reflect_priority "{{#iter}}{{loop.index}}:{{this}};{{/iter}}|{{#iter | take(2)}}{{this}}{{/iter}}|{{#if iter}}Y{{else}}N{{/if}}|{{^iter}}I{{else}}N{{/iter}}|{{iter.size}}|{{#vec}}{{loop.index}}:{{this}};{{/vec}}|{{#vec | take(2)}}{{this}}{{/vec}}|{{#if vec}}Y{{else}}N{{/if}}|{{^vec}}I{{else}}N{{/vec}}|{{vec.size}}")
    add_codegen_case(truthy_struct          "{{#if sub}}Y{{else}}N{{/if}}" CaseStructSectionData)
    add_codegen_case(inverted_struct        "{{^sub}}E{{else}}N{{/sub}}" CaseStructSectionData)
    add_codegen_case(truthy_unique_ptr      "{{#if p}}T{{else}}F{{/if}}" CaseTruthyPtrData)
    add_codegen_case(inverted_unique_ptr    "{{^p}}E{{else}}N{{/p}}" CaseTruthyPtrData)
    add_codegen_case(truthy_forward_list    "{{#if fl}}Y{{else}}N{{/if}}" CaseForwardListData)
    add_codegen_case(inverted_forward_list  "{{^fl}}E{{else}}N{{/fl}}" CaseForwardListData)
    add_codegen_case(filter_truncate_neg "{{name | truncate(-1)}}")
    add_codegen_case(if_filter_negated     "{{#if !qty | eq(3)}}YES{{else}}NO{{/if}}")
    add_codegen_case(cased_upper           "{{name | upper}}")
    add_codegen_case(cased_lower_raw       "{{{name | lower}}}")
    add_codegen_case(filter_trim_left      "{{name | trim | left(5)}}")
    add_codegen_case(filter_trim_left_chars "{{name | trim(\"x\") | left(4)}}")
    add_codegen_case(filter_numify_precision "{{numeric | numify | precision(1)}}")
    add_codegen_case(filter_mod_zero      "{{qty | mod(0)}}")
    add_codegen_case(filter_div_zero      "{{qty | div(0)}}")
    add_codegen_case(filter_format_invalid "{{qty | format(\".2z\")}}")
    add_codegen_case(filter_mod_zero_in_loop "{{#items}}{{count | mod(0)}}{{/items}}")
    add_codegen_case(filter_mod_zero_in_else "{{#empty}}ok{{else}}{{#items}}{{qty | mod(0)}}{{/items}}{{/empty}}")
    add_codegen_case(filter_format_invalid_in_else "{{#empty}}ok{{else}}{{#items}}{{qty | format(\".2z\")}}{{/items}}{{/empty}}")
    add_codegen_case(filter_charptr_format_invalid "{{text_ptr | format(\".2z\")}}" CaseStringPointerData)
    add_codegen_case(filter_charptr_format_valid "{{text_ptr | format(\".2\")}}" CaseStringPointerData)
    add_codegen_case(filter_precision_huge "{{ratio | precision(1000000000)}}")
    add_codegen_case(filter_repeat_huge    "{{name | repeat(2147483647)}}")
    add_codegen_case(filter_pad_huge       "{{name | pad(100001)}}")
    add_codegen_case(filter_indent_huge    "{{name | indent(2147483647)}}")
    add_codegen_case(cmp_unsigned_mix    "{{#if zero < umax}}Y{{else}}N{{/if}}{{#if umax > zero}}Y{{else}}N{{/if}}{{#if big > 0}}Y{{else}}N{{/if}}{{#if umax > big}}Y{{else}}N{{/if}}" CaseUnsignedData)
    add_codegen_case(cmp_optional_u64    "{{#if umax == opt_umax}}Y{{else}}N{{/if}}" CaseUnsignedData)
    add_codegen_case(cmp_u64_literal_near "{{#if umax2 == 18446744073709551615}}Y{{else}}N{{/if}}" CaseUnsignedData)
    add_codegen_case(cmp_u64_literal_lt   "{{#if umax2 < 18446744073709551615}}Y{{else}}N{{/if}}" CaseUnsignedData)
    add_codegen_case(cmp_str_u64_literal  "{{#if smax2 < 18446744073709551615}}Y{{else}}N{{/if}}" CaseUnsignedData)
    add_codegen_case(cmp_i64_literal_min  "{{#if lmin == -9223372036854775808}}Y{{else}}N{{/if}}" CaseUnsignedData)
    add_codegen_case(logic_root           "{{#if root.active && root.qty}}Y{{else}}N{{/if}}")
    add_codegen_case(logic_not_root       "{{#if !root.active}}Y{{else}}N{{/if}}")
    add_codegen_case(pluralize_empty      "{{qty | pluralize(\"\", \"items\")}}")
    add_codegen_case(pluralize_float      "{{ratio | pluralize(\"item\", \"items\")}}|{{numeric | pluralize(\"item\", \"items\")}}")
    add_codegen_case(cmp_double_u64      "{{#if dmax == umax}}Y{{else}}N{{/if}}" CaseUnsignedData)
    add_codegen_case(cmp_string_u64      "{{#if smax == umax}}Y{{else}}N{{/if}}" CaseUnsignedData)
    add_codegen_case(cmp_u64_dynamic_str "{{#if umax == smax2}}Y{{else}}N{{/if}}{{#if umax > smax2}}Y{{else}}N{{/if}}" CaseUnsignedData)
    add_codegen_case(cmp_u64_float_string "{{#if near_u64 == rounded_u64}}Y{{else}}N{{/if}}{{#if near_u64 == 12724082419301259838.0}}Y{{else}}N{{/if}}" CaseUnsignedData)
    add_codegen_case(cmp_enum_u64_string "{{#if level_n < smax2}}Y{{else}}N{{/if}}" CaseUnsignedData)
    add_codegen_case(cmp_exponent        "{{#if ratio == 1.5e0}}Y{{else}}N{{/if}}")
    add_codegen_case(cmp_huge_string      "{{#if invalid_numeric > 0}}Y{{else}}N{{/if}}")
    add_codegen_case(cmp_float_str_precision "{{#if numeric == ratio}}Y{{else}}N{{/if}}")
    add_codegen_case(float_emit           "{{ratio}}|{{ceiling}}")
    add_codegen_case(cmp_exponent_308    "{{#if ratio == 1e308}}Y{{else}}N{{/if}}")
    add_codegen_case(cmp_subnormal_literals "{{#if ratio == 5e-324}}A{{/if}}{{#if ratio == 2.4703282292062328e-324}}B{{/if}}{{#if ratio == 2.2250738585072009e-308}}C{{/if}}{{#if ratio == 2.2250738585072014e-308}}D{{/if}}{{#if ratio == -5e-324}}E{{/if}}{{#if ratio != 5e-324}}N{{/if}}")
    add_codegen_case(filter_mixed_order  "{{qty | add(1) | repeat(2)}}")
    add_codegen_case(filter_negative_arg "{{qty | add(-1)}}")
    add_codegen_case(size_if             "{{#if items.size}}Y{{else}}N{{/if}}")
    add_codegen_case(size_cmp            "{{#if items.size == 2}}Y{{else}}N{{/if}}")
    add_codegen_case(size_section        "{{#items.size}}Y{{else}}N{{/items.size}}")
    add_codegen_case(cmp_this_string     "{{#tags}}{{#if this == \"t1\"}}Y{{else}}N{{/if}}{{/tags}}")
    add_codegen_case(cmp_loop_index      "{{#items}}{{#if loop.index == 0}}F{{else}}N{{/if}}{{/items}}")
    add_codegen_case(cmp_loop_index1     "{{#items}}{{#if loop.index1 == 1}}F{{else}}N{{/if}}{{/items}}")
    add_codegen_case(cmp_loop_size       "{{#items}}{{#if loop.size == 2}}S{{else}}N{{/if}}{{/items}}")
    add_codegen_case(cmp_loop_roots      "{{#items}}{{#if qty == limit}}Y{{else}}N{{/if}}{{/items}}")
    add_codegen_case(cmp_loop_value_rhs  "{{#items}}{{#if qty == count}}Y{{else}}N{{/if}}{{/items}}")
    add_codegen_case(cmp_loop_bool       "{{#items}}{{#if on == active}}Y{{else}}N{{/if}}{{/items}}")
    add_codegen_case(cmp_rhs_loop_index  "{{#items}}{{#if qty == loop.index}}Y{{else}}N{{/if}}{{/items}}")
    add_codegen_case(cmp_rhs_this_numeric "{{#items}}{{#if loop.index == this}}Y{{else}}N{{/if}}{{/items}}")
    add_codegen_case(cmp_rhs_loop_index1 "{{#items}}{{#if qty == loop.index1}}Y{{else}}N{{/if}}{{/items}}")
    add_codegen_case(cmp_rhs_loop_size   "{{#items}}{{#if qty == loop.size}}Y{{else}}N{{/if}}{{/items}}")
    add_codegen_case(cmp_rhs_this_string "{{#items}}{{#if name == this}}Y{{else}}N{{/if}}{{/items}}")
    add_codegen_case(cmp_rhs_loop_parent_index
      "{{#items}}{{#tags}}{{#if loop.index == loop.parent.index}}Y{{else}}N{{/if}}{{/tags}}{{/items}}")
    add_codegen_case(cmp_rhs_loop_parent_index1
      "{{#items}}{{#tags}}{{#if loop.index1 == loop.parent.index1}}Y{{else}}N{{/if}}{{/tags}}{{/items}}")
    add_codegen_case(cmp_rhs_loop_parent_size
      "{{#items}}{{#tags}}{{#if loop.parent.size == 2}}Y{{else}}N{{/if}}{{/tags}}{{/items}}")
    add_codegen_case(cmp_lhs_loop_parent_index
      "{{#items}}{{#tags}}{{#if loop.parent.index == loop.index}}Y{{else}}N{{/if}}{{/tags}}{{/items}}")
    add_codegen_case(loop_parent_emit_index
      "{{#items}}{{#tags}}{{loop.parent.index}}/{{/tags}}{{/items}}")
    add_codegen_case(loop_parent_emit_index1
      "{{#items}}{{#tags}}{{loop.parent.index1}}/{{/tags}}{{/items}}")
    add_codegen_case(loop_parent_emit_size
      "{{#items}}{{#tags}}{{loop.parent.size}}/{{/tags}}{{/items}}")
    add_codegen_case(loop_parent_emit_no_grandparent
      "{{#items}}{{loop.parent.index}}|{{/items}}")
    add_codegen_case(loop_parent_emit_nonmeta
      "{{#items}}{{#tags}}{{loop.parent.name}}|{{/tags}}{{/items}}")
    add_codegen_case(loop_parent_emit_bare
      "{{#items}}{{#tags}}[{{loop.parent}}]{{/tags}}{{/items}}")
    add_codegen_case(loop_unknown_emit
      "{{#items}}[{{loop.foo}}]{{/items}}")
    add_codegen_case(loop_parent_if_bare
      "{{#items}}{{#tags}}{{#if loop.parent}}Y{{else}}N{{/if}}{{/tags}}{{/items}}")
    add_codegen_case(loop_unknown_if
      "{{#items}}{{#if loop.foo}}Y{{else}}N{{/if}}{{/items}}")
    add_codegen_case(loop_unknown_section
      "{{#items}}{{#loop.foo}}X{{else}}E{{/loop.foo}}|{{/items}}")
    add_codegen_case(loop_parent_section_bare
      "{{#items}}{{#tags}}{{#loop.parent}}X{{else}}E{{/loop.parent}}|{{/tags}}{{/items}}")
    add_codegen_case(loop_unknown_inverted
      "{{#items}}{{^loop.foo}}X{{/loop.foo}}|{{/items}}")
    add_codegen_case(loop_parent_inverted_bare
      "{{#items}}{{#tags}}{{^loop.parent}}X{{/loop.parent}}|{{/tags}}{{/items}}")
    add_codegen_case(loop_parent_if_index
      "{{#items}}{{#tags}}{{#if loop.parent.index == 0}}P{{else}}N{{/if}}{{/tags}}{{/items}}")
    add_codegen_case(loop_parent_if_size
      "{{#items}}{{#tags}}{{#if loop.parent.size == 2}}P{{else}}N{{/if}}{{/tags}}{{/items}}")
    add_codegen_case(loop_parent_section_first
      "{{#items}}{{#tags}}{{#loop.parent.is_first}}F{{/loop.parent.is_first}}{{/tags}}{{/items}}")
    add_codegen_case(loop_parent_inverted_first
      "{{#items}}{{#tags}}{{^loop.parent.is_first}}N{{/loop.parent.is_first}}{{/tags}}{{/items}}")
    add_codegen_case(loop_real_emit
      "{{#items}}[{{loop.foo}}]{{/items}}" CaseLoopData)
    add_codegen_case(loop_real_raw
      "{{#items}}[{{{loop.foo}}}]{{/items}}" CaseLoopData)
    add_codegen_case(loop_real_size
      "{{#items}}[{{loop.foo.size}}]{{/items}}" CaseLoopData)
    add_codegen_case(loop_real_section
      "{{#items}}{{#loop.foo}}X{{else}}E{{/loop.foo}}|{{/items}}" CaseLoopData)
    add_codegen_case(loop_real_inverted
      "{{#items}}{{^loop.foo}}X{{else}}E{{/loop.foo}}|{{/items}}" CaseLoopData)
    add_codegen_case(loop_unknown_map_if
      "{{#config}}{{#if loop.foo}}Y{{else}}N{{/if}}{{/config}}" CaseMapData)
    add_codegen_case(loop_unknown_nested_if
      "{{#items}}{{#tags}}{{#if loop.foo}}Y{{else}}N{{/if}}{{/tags}}{{/items}}")
    add_codegen_case(loop_unknown_top_else_break
      "{{#loop.foo}}A{{else}}{{#break}}B{{/loop.foo}}TAIL")
    add_codegen_case(loop_real_break_else
      "{{#items}}[{{#loop.foo}}A{{else}}{{#break}}B{{/loop.foo}}]{{/items}}TAIL" CaseLoopData)
    add_codegen_case(loop_real_continue_else
      "{{#items}}[{{#loop.foo}}A{{else}}{{#continue}}B{{/loop.foo}}]{{/items}}TAIL" CaseLoopData)
    add_codegen_case(loop_root_only_emit
      "{{#items}}[{{loop.foo}}]{{/items}}" CaseRootLoopData)
    add_codegen_case(loop_root_only_section
      "{{#items}}{{#loop.foo}}X{{else}}E{{/loop.foo}}{{/items}}" CaseRootLoopData)
    add_codegen_case(loop_root_only_inverted
      "{{#items}}{{^loop.foo}}X{{else}}Y{{/loop.foo}}{{/items}}" CaseRootLoopData)
    add_codegen_case(loop_root_only_size
      "{{#items}}[{{loop.foo.size}}]{{/items}}" CaseRootLoopData)
    add_codegen_case(loop_map_emit
      "{{#config}}[{{loop.foo}}]{{/config}}" CaseMapData)
    add_codegen_case(loop_map_section
      "{{#config}}{{#loop.foo}}X{{else}}E{{/loop.foo}}{{/config}}" CaseMapData)
    add_codegen_case(loop_filt_upper
      "{{#items}}{{loop.foo | upper}}{{/items}}" CaseLoopData)
    add_codegen_case(loop_filt_absent
      "{{loop.foo | upper}}")
    add_codegen_case(map_meta_index
      "{{#config}}{{loop.index}}:{{name}} {{/config}}" CaseMapData)
    add_codegen_case(list_meta_index
      "{{#items}}{{loop.index}}:{{name}} {{/items}}" CaseListData)
    add_codegen_case(list_filtered_meta
      "{{#items | take(1)}}{{loop.index}}{{/items}}" CaseListData)
    add_codegen_case(map_filtered_value
      "{{#config | take(1)}}{{name}}{{/config}}" CaseMapData)
    add_codegen_case(raw_loop_meta
      "{{#items}}{{{loop.index}}}{{/items}}" CaseListData)
    add_codegen_case(raw_parent_meta
      "{{#items}}{{#tags}}{{{loop.parent.size}}}{{/tags}}{{/items}}")
    add_codegen_case(filter_loop_meta_absent
      "{{#items}}{{loop.index | add(1)}}{{/items}}")
    add_codegen_case(filter_parent_meta_absent
      "{{#items}}{{#tags}}{{loop.parent.size | add(1)}}{{/tags}}{{/items}}")
    add_codegen_case(vector_pair_loop_field
      "{{#pairs}}[{{loop.foo}}]{{/pairs}}" CasePairData)
    add_codegen_case(parent_size_root_field
      "{{loop.parent.size}}" CaseParentSizeData)
    add_codegen_case(parent_size_root_field_filtered
      "{{loop.parent.size | lower}}" CaseParentSizeData)
    add_codegen_case(scalar_section_parent_meta
      "{{#items}}{{#on}}T{{else}}{{loop.parent.size}}{{/on}}{{/items}}" CaseScalarParentData)
    add_codegen_case(optional_section_parent_meta
      "{{#items}}{{#opt_limit}}{{loop.parent.size}}{{/opt_limit}}{{/items}}" CaseScalarParentData)
    add_codegen_case(string_section_parent_meta
      "{{#items}}{{#name}}{{loop.parent.size}}{{/name}}{{/items}}" CaseScalarParentData)
    add_codegen_case(optional_section_loop_index
      "{{#items}}{{#opt_limit}}{{loop.index}}{{/opt_limit}}{{/items}}" CaseScalarParentData)
    add_codegen_case(nested_section_parent_meta
      "{{#items}}{{#tags}}[{{loop.parent.index}}:{{loop.parent.size}}]{{/tags}}{{/items}}" CaseParentSizeData)
    add_codegen_case(lps_section_real
      "{{#loop.parent.size}}X{{else}}E{{/loop.parent.size}}|" CaseParentSizeData)
    add_codegen_case(lps_inverted_real
      "{{^loop.parent.size}}X{{else}}Y{{/loop.parent.size}}|" CaseParentSizeData)
    add_codegen_case(mo_plain
      "{{#items}}{{name}}{{/items}}" CaseMoveListData)
    add_codegen_case(mo_join
      "{{#items | join(\",\")}}{{name}}{{/items}}" CaseMoveListData)
    add_codegen_case(mo_reverse
      "{{#items | reverse}}{{name}}{{/items}}" CaseMoveListData)
    add_codegen_case(mo_take
      "{{#items | take(1)}}{{name}}{{/items}}" CaseMoveListData)
    add_codegen_case(mo_stride
      "{{#items | stride(1,1)}}{{name}}{{/items}}" CaseMoveListData)
    add_codegen_case(neg_take
      "{{#items | take(-1)}}{{name}}{{/items}}")
    add_codegen_case(dbl_stride
      "{{#items | stride(2,1) | stride(1,1)}}{{name}}{{/items}}")
    add_codegen_case(fl_indexed
      "{{#items}}{{loop.index}}:{{name}} {{/items}}" CaseForwardData)
    add_codegen_case(fl_take
      "{{#items | take(2)}}{{name}}{{/items}}" CaseForwardData)
    add_codegen_case(fl_join
      "{{#items | join(\",\")}}{{name}}{{/items}}" CaseForwardData)
    add_codegen_case(stride_skip_pipeline
      "{{#items | stride(1,1) | skip(1)}}{{this}}{{/items}}" CaseStrideData)
    add_codegen_case(stride_skip_rev_pipeline
      "{{#items | reverse | stride(1,1) | skip(1)}}{{this}}{{/items}}" CaseStrideData)
    add_codegen_case(join_empty_sep
      "{{#items | join(\"\")}}{{name}}{{/items}}")
    add_codegen_case(if_loop_foo_real_field
      "{{#items}}{{#if loop.foo}}[{{name}}]{{else}}N{{/if}}{{/items}}" CaseLoopData)
    add_codegen_case(cmp_loop_index_self
      "{{#items}}{{#if loop.index == loop.index}}Y{{else}}N{{/if}}{{/items}}" CaseStrideData)
    add_codegen_case(cmp_score_target_var_rhs
      "{{#items}}{{#if score == target}}Y{{else}}N{{/if}}{{/items}}" CaseScoreData)
    add_codegen_case(cmp_parent_index_eq_zero
      "{{#items}}{{#tags}}{{#if loop.parent.index == 0}}P{{else}}N{{/if}}{{/tags}}{{/items}}" CaseNestedTagsData)
    add_codegen_case(at_section_index1
      "{{#items}}{{#loop.index1}}A{{/loop.index1}}{{/items}}")
    add_codegen_case(at_section_size
      "{{#items}}{{#loop.size}}S{{/loop.size}}{{/items}}")
    add_codegen_case(at_section_index1_inverted
      "{{#items}}{{^loop.index1}}X{{/loop.index1}}{{/items}}")
    add_codegen_case(at_section_else
      "{{#items}}{{#loop.is_first}}F{{else}}N{{/loop.is_first}}{{/items}}")
    add_codegen_case(at_section_inverted_else
      "{{#items}}{{^loop.is_first}}N{{else}}F{{/loop.is_first}}{{/items}}")
    add_codegen_case(lp_section_first
      "{{#tags}}{{#elems}}{{#loop.parent.is_first}}P{{else}}E{{/loop.parent.is_first}}{{name}}{{/elems}}{{/tags}}" CaseNestData)
    add_codegen_case(lp_inverted_first
      "{{#tags}}{{#elems}}{{^loop.parent.is_first}}N{{/loop.parent.is_first}}{{name}}{{/elems}}{{/tags}}" CaseNestData)
    add_codegen_case(fl_rev_take_last
      "{{#items | reverse | take_last(2)}}{{name}}{{/items}}" CaseForwardData)
    add_codegen_case(fl_size
      "{{items.size}}" CaseForwardData)
    add_codegen_case(fl_size_in_loop
      "{{#items}}[{{items.size}}]{{/items}}" CaseForwardData)
    add_codegen_case(stride_zero
      "{{#items | stride(0,0)}}{{name}}{{/items}}")
    add_codegen_case(join_continue_last
      "{{#items | join(\",\")}}{{#if loop.is_last}}{{#continue}}{{/if}}{{name}}{{/items}}Z")
    add_codegen_case(cmp_string_int      "{{#if numeric == age}}Y{{else}}N{{/if}}")
    add_codegen_case(cmp_invalid_string  "{{#if invalid_numeric == age}}Y{{else}}N{{/if}}")
    add_codegen_case(cmp_string_float    "{{#if numeric == ratio}}Y{{else}}N{{/if}}")
    add_codegen_case(cmp_int_string      "{{#if qty == alias}}Y{{else}}N{{/if}}")
    add_codegen_case(cmp_float_vars      "{{#if ratio >= ceiling}}Y{{else}}N{{/if}}")
    add_codegen_case(cmp_optional_rhs    "{{#if qty == opt_limit}}Y{{else}}N{{/if}}")
    add_codegen_case(cmp_optional_lhs    "{{#if opt_limit == qty}}Y{{else}}N{{/if}}")
    add_codegen_case(cmp_enum_literal    "{{#if level == 1}}Y{{else}}N{{/if}}")
    add_codegen_case(cmp_enum_var        "{{#if level == other_level}}Y{{else}}N{{/if}}")
    add_codegen_case(two_stage_nested_take "{{#tags}}{{#items | take(1)}}{{name}}{{/items}}{{/tags}}")
    add_codegen_case(two_stage_nested_index "{{#tags}}{{#items}}{{loop.index}}{{name}}{{/items}}{{/tags}}")
    add_codegen_case(if_loop_active      "{{#items}}{{#if active}}T{{else}}F{{/if}}{{/items}}")
    add_codegen_case(if_loop_not_active  "{{#items}}{{#if !active}}F{{else}}T{{/if}}{{/items}}")
    add_codegen_case(if_loop_and         "{{#items}}{{#if active && age}}A{{else}}B{{/if}}{{/items}}")
    add_codegen_case(if_loop_or          "{{#items}}{{#if active || age}}A{{else}}B{{/if}}{{/items}}")
    add_codegen_case(if_loop_filtered    "{{#items}}{{#if age | gt(18)}}A{{else}}B{{/if}}{{/items}}")
    add_codegen_case(cmp_bool_section_loop
      "{{#active}}{{#if loop.index == 0}}F{{else}}N{{/if}}{{/active}}")
    add_codegen_case(cmp_optional_section_loop
      "{{#opt}}{{#if loop.index == 0}}F{{else}}N{{/if}}{{/opt}}")
    add_codegen_case(cmp_number_section_loop
      "{{#age}}{{#if loop.index == 0}}F{{else}}N{{/if}}{{/age}}")
    add_codegen_case(cmp_inherited_bool_loop
      "{{#items}}{{#active}}{{#if loop.index == 0}}F{{else}}N{{/if}}{{/active}}{{/items}}")
    add_codegen_case(cmp_inherited_optional_loop
      "{{#items}}{{#opt_limit}}{{#if loop.index == 0}}F{{else}}N{{/if}}{{/opt_limit}}{{/items}}")
    add_codegen_case(size_loop_root_fallback
      "{{#items}}{{tags.size}}{{/items}}")
    add_codegen_case(size_loop_current_item
      "{{#items}}{{name.size}}{{/items}}")
    add_codegen_case(size_root_items_from_tags
      "{{#tags}}{{items.size}}{{/tags}}")
    add_codegen_case(size_loop_vs_root
      "{{#items}}{{name.size}}|{{root.name.size}}{{/items}}")
    add_codegen_case(size_scalar_age "{{age.size}}")
    add_codegen_case(size_enum_level "{{level.size}}")
    add_codegen_case(size_optional_opt "{{opt.size}}")
    add_codegen_case(size_reflectable_profile "{{profile.size}}")
    add_codegen_case(size_scalar_name "{{name.size}}")
    add_codegen_case(size_container_items "{{items.size}}")
    add_codegen_case(size_cstring_text_ptr "{{text_ptr.size}}")
    add_codegen_case(control_break
      "{{#items}}{{name}}{{#if loop.is_first}}{{else}}{{#break}}{{/if}}{{/items}}Z")
    add_codegen_case(control_continue
      "{{#items}}{{#if loop.is_first}}{{else}}{{#continue}}{{/if}}{{name}}{{/items}}Z")
    add_codegen_case(control_section_else_break
      "{{#items}}{{#active}}{{name}}{{else}}{{#break}}{{/active}}{{/items}}Z")
    add_codegen_case(control_section_else_continue
      "{{#items}}{{#active}}{{name}}{{else}}{{#continue}}{{/active}}{{/items}}Z")
    add_codegen_case(control_inverted_else_break
      "{{#items}}{{^active}}{{name}}{{else}}{{#break}}{{/active}}{{/items}}Z")
    add_codegen_case(control_inverted_else_continue
      "{{#items}}{{^active}}{{name}}{{else}}{{#continue}}{{/active}}{{/items}}Z")
    add_codegen_case(control_nested_container_break
      "{{#items}}[{{#tags}}{{this}}{{#if loop.is_last}}{{else}}{{#break}}{{/if}}{{/tags}}]{{/items}}Z")
    add_codegen_case(control_nested_container_continue
      "{{#items}}[{{#tags}}{{#if loop.index}}{{#continue}}{{/if}}{{this}}{{/tags}}]{{/items}}Z")
    add_codegen_case(control_scalar_break
      "{{#items}}{{#active}}A{{#break}}{{/active}}{{/items}}Z")
    add_codegen_case(control_scalar_continue
      "{{#items}}{{#active}}A{{#continue}}{{/active}}{{/items}}Z")
    add_codegen_case(control_optional_break
      "{{#items}}{{#opt_limit}}A{{#break}}{{/opt_limit}}{{/items}}Z")
    add_codegen_case(control_optional_continue
      "{{#items}}{{#opt_limit}}A{{#continue}}{{/opt_limit}}{{/items}}Z")
    add_codegen_case(control_inverted_break
      "{{#items}}{{^active}}A{{#break}}{{/active}}{{/items}}Z")
    add_codegen_case(control_inverted_continue
      "{{#items}}{{^active}}A{{#continue}}{{/active}}{{/items}}Z")
    add_codegen_case(control_top_break
      "A{{#break}}B")
    add_codegen_case(control_top_continue
      "A{{#continue}}B")
    add_codegen_case(control_join_break
      "{{#items | join(\",\")}}{{name}}{{#if loop.is_first}}{{else}}{{#break}}{{/if}}{{/items}}Z")
    add_codegen_case(control_join_continue
      "{{#items | join(\",\")}}{{#if loop.is_first}}{{#continue}}{{/if}}{{name}}{{/items}}Z")
    add_codegen_case(control_reverse_break
      "{{#items | reverse}}{{name}}{{#if loop.is_first}}{{else}}{{#break}}{{/if}}{{/items}}Z")
    add_codegen_case(control_stride_continue
      "{{#tags | stride(1,1)}}{{#if loop.index}}{{#continue}}{{/if}}{{this}}{{/tags}}Z")
    add_codegen_case(control_take_break
      "{{#items | take(2)}}{{name}}{{#break}}{{/items}}Z")
    add_codegen_case(control_number_section
      "{{#items}}{{#age}}A{{#continue}}{{/age}}{{/items}}Z")
    add_codegen_case(control_enum_section
      "{{#items}}{{#level}}A{{#break}}{{/level}}{{/items}}Z")
    add_codegen_case(control_syntax_break
      "{{#users}}{{name}}{{#if loop.is_last}}.{{else}}{{#break}}{{/if}}{{/users}}")
    add_codegen_case(control_scalar_break_trailing
      "{{#active}}{{#break}}{{/active}}TAIL")
    add_codegen_case(control_scalar_continue_trailing
      "{{#active}}{{#continue}}{{/active}}TAIL")
    add_codegen_case(control_optional_break_trailing
      "{{#opt_limit}}{{#break}}{{/opt_limit}}TAIL")
    add_codegen_case(control_optional_continue_trailing
      "{{#opt_limit}}{{#continue}}{{/opt_limit}}TAIL")
    add_codegen_case(control_inverted_body_break_trailing
      "{{^empty}}{{#break}}{{/empty}}TAIL")
    add_codegen_case(control_inverted_body_continue_trailing
      "{{^empty}}{{#continue}}{{/empty}}TAIL")
    add_codegen_case(control_inverted_else_break_trailing
      "{{^active}}{{else}}{{#break}}{{/active}}TAIL")
    add_codegen_case(control_inverted_else_continue_trailing
      "{{^active}}{{else}}{{#continue}}{{/active}}TAIL")
    add_codegen_case(control_partial_break_trailing
      "{{#partialdef stop}}P{{#break}}{{/partialdef}}{{#items}}{{>stop}}TAIL{{/items}}Z")
    add_codegen_case(control_partial_continue_trailing
      "{{#partialdef skip}}P{{#continue}}{{/partialdef}}{{#items}}{{>skip}}TAIL{{/items}}Z")
    add_codegen_case(bind_conflict_var
      "{{#items}}[{{items.name}}]{{/items}}")
    add_codegen_case(bind_conflict_filter
      "{{#items}}[{{items.name | upper}}]{{/items}}")
    add_codegen_case(bind_conflict_section
      "{{#items}}({{#items.children}}[{{this}}]{{else}}E{{/items.children}}){{/items}}")
    add_codegen_case(bind_conflict_inverted
      "{{#items}}({{^items.children}}E{{else}}N{{/items.children}}){{/items}}")
    add_codegen_case(bind_conflict_fallback
      "{{#items}}[{{items.label}}|{{items.label | upper}}]{{/items}}")
    add_codegen_case(bind_loop_filter
      "{{#items}}[{{items.name | upper}}]{{/items}}")
    add_codegen_case(bind_loop_section
      "{{#items}}({{#items.children}}[{{this}}]{{else}}NONE{{/items.children}}){{/items}}")
    add_codegen_case(bind_loop_inverted
      "{{#items}}({{^items.children}}EMPTY{{else}}HAS{{/items.children}}/{{^items.active}}OFF{{else}}ON{{/items.active}}){{/items}}")
    add_codegen_case(bind_loop_nested
      "{{#groups}}{{#items}}{{groups.title | upper}}:{{#groups.tags}}[{{this}}]{{else}}-{{/groups.tags}}:{{^groups.tags}}NO{{else}}YES{{/groups.tags}}|{{/items}}{{/groups}}")
    add_codegen_case(cmp_rhs_this_vs_items
      "{{#items}}{{#if this == items}}Y{{else}}N{{/if}}{{/items}}")
    add_codegen_case(cmp_rhs_this_ne_items
      "{{#items}}{{#if this != items}}Y{{else}}N{{/if}}{{/items}}")
    add_codegen_case(cmp_rhs_loop_bind_subkey
      "{{#items}}{{#if name == items.name}}Y{{else}}N{{/if}}{{/items}}")
    add_codegen_case(loop_unknown_cmp_lhs
      "{{#items}}{{#if loop.foo == \"REAL\"}}Y{{else}}N{{/if}}{{/items}}")
    add_codegen_case(loop_unknown_cmp_rhs
      "{{#items}}{{#if name == loop.foo}}Y{{else}}N{{/if}}{{/items}}")
    add_codegen_case(loop_index_size_err
      "{{#items}}{{loop.index.size}}{{/items}}")
    add_codegen_case(loop_parent_index_size_err
      "{{#groups}}{{#items}}{{loop.parent.index.size}}{{/items}}{{/groups}}")
    add_codegen_case(loop_index_size_filter_err
      "{{#items}}{{loop.index.size | add(1)}}{{/items}}")
    add_codegen_case(loop_parent_index_size_filter_err
      "{{#groups}}{{#items}}{{loop.parent.index.size | add(1)}}{{/items}}{{/groups}}")
    add_codegen_case(root_explicit_loop_meta
      "{{#groups}}{{#items}}[{{root.loop.index}},{{root.loop.parent.index}},{{#if root.loop.index}}T{{else}}F{{/if}},{{#if root.loop.index == 42}}E{{else}}X{{/if}},{{#if root.loop.parent.index == 77}}P{{else}}Q{{/if}},{{#if tag == root.loop.index}}M{{else}}N{{/if}},{{root.loop.index | add(1)}}]{{/items}}{{/groups}}")
    add_codegen_case(enum_float_cmp
      "{{#if level == 1.0}}A{{else}}a{{/if}}{{#if level == 1.5}}B{{else}}b{{/if}}{{#if level != 1.5}}C{{else}}c{{/if}}{{#if level < 1.5}}D{{else}}d{{/if}}{{#if level == ratio_one}}E{{else}}e{{/if}}{{#if level == ratio_half}}F{{else}}f{{/if}}")
    add_codegen_case(cmp_rhs_this_enum
      "{{#vals}}{{#if level == this}}Y{{else}}N{{/if}}{{/vals}}")
    add_codegen_case(cmp_rhs_loop_index_only
      "{{#vals}}{{#if target == loop.index}}Y{{else}}N{{/if}}{{/vals}}")
    add_codegen_case(cmp_lhs_loop_is_first
      "{{#vals}}{{#if loop.is_first == 1}}F{{else}}O{{/if}}{{/vals}}")
    add_codegen_case(enum_this_float
      "{{#dvals}}{{#if level == this}}Y{{else}}N{{/if}}{{/dvals}}")
    add_codegen_case(enum_signed_u64_cmp
      "{{#if neg_enum == umax}}A{{else}}a{{/if}}{{#if neg_enum < umax}}B{{else}}b{{/if}}{{#if neg_enum != umax}}C{{else}}c{{/if}}{{#if umax == neg_enum}}D{{else}}d{{/if}}{{#if umax > neg_enum}}E{{else}}e{{/if}}{{#if u64_enum == neg_i}}F{{else}}f{{/if}}{{#if u64_enum > neg_i}}G{{else}}g{{/if}}")
    add_codegen_case(glz_alias_fields
      "{{alias}}|{{nested.display}}|{{#items}}[{{alias}}:{{items.alias}}:{{alias | upper}}]{{/items}}|{{#if alias == \"ROOT_ALIAS\"}}Y{{else}}N{{/if}}")
    add_codegen_case(enum_emit_output
      "{{level}}|{{{level}}}|{{level | upper}}|{{unknown_level}}|{{{unknown_level}}}")
    add_codegen_case(raw_this_tags
      "{{#tags}}{{this}}|{{{this}}}|{{&this}};{{/tags}}")
    add_codegen_case(raw_this_vals
      "{{#vals}}{{this}}|{{{this}}};{{/vals}}")
    add_codegen_case(opt_enum_filter
      "{{opt_level | upper}}|{{opt_empty | default(\"NONE\")}}|{{opt_num | add(5)}}")
    add_codegen_case(u64_enum_name_cmp
      "{{#if u64_enum == \"max\"}}A{{else}}a{{/if}}{{#if u64_enum != \"near_max\"}}B{{else}}b{{/if}}{{#if u64_enum == max_name}}C{{else}}c{{/if}}{{#if u64_zero < \"max\"}}D{{else}}d{{/if}}")
    add_codegen_case(string_ptr_ops
      "{{text_ptr}}|{{{text_ptr}}}|{{text_ptr | upper}}|{{text_ptr.size}}|{{#if text_ptr}}T{{else}}F{{/if}}|{{^text_ptr}}E{{/text_ptr}}")
    add_codegen_case(glz_merge_fields
      "{{title_ptr}}|{{{note_ptr}}}|{{title_ptr.size}}|{{note_ptr.size}}|{{#if title_ptr}}T{{else}}F{{/if}}|{{#note_ptr}}[{{note_ptr | upper}}]{{else}}E{{/note_ptr}}|{{code}}|{{label}}")
    add_codegen_case(zero_reflect_lit "plain")
    add_codegen_case(zero_reflect_unknown_emit "[{{loop.foo}}]")
    add_codegen_case(zero_reflect_unknown_filter "{{loop.foo | upper}}")
    add_codegen_case(zero_reflect_section "{{#loop.foo}}X{{else}}Y{{/loop.foo}}|{{^loop.foo}}Z{{/loop.foo}}")
    add_codegen_case(zero_reflect_size "{{loop.foo.size}}")
    # partial の通常ケースはスコープごとに個別名前空間へ生成し、
    # test_codegen_live_partials.cpp で VM と比較する。
    function(add_codegen_case_partial name tmpl)
      set(out ${CG_LIVE_DIR}/case_${name}.hpp)
      add_custom_command(OUTPUT ${out}
        COMMAND $<TARGET_FILE:injamm_codegen> -e "${tmpl}" -t CaseData -p case_${name} -n case_${name} -o ${out}
        DEPENDS injamm_codegen
        VERBATIM)
      set(CG_LIVE_HEADERS ${CG_LIVE_HEADERS} ${out} PARENT_SCOPE)
    endfunction()
    add_codegen_case_partial(partial_loop      "{{#partialdef g}}{{name}}{{/partialdef}}{{#items}}{{>g}}{{/items}}")
    add_codegen_case_partial(partial_root      "{{#partialdef h}}{{root.name}}-{{name}}{{/partialdef}}{{#items}}{{>h}}{{/items}}")
    add_codegen_case_partial(partial_root_explicit "{{#partialdef h}}{{root.name}}{{/partialdef}}{{#items}}{{>h}}{{/items}}")
    add_codegen_case_partial(partial_root_cmp "{{#partialdef h}}{{#if name == root.name}}Y{{else}}N{{/if}}{{/partialdef}}{{#items}}{{>h}}{{/items}}")
    add_codegen_case_partial(partial_toplevel  "{{#partialdef t}}{{name}}{{/partialdef}}{{>t}}")
    add_codegen_case_partial(partial_scope_refs
      "{{#partialdef s}}{{root_only}}|{{profile.name}}|{{profile_2E_name}}|{{root_only | upper}}|{{#if active}}T{{else}}F{{/if}}|{{#if age > 18}}G{{else}}S{{/if}}|{{#if active && age}}A{{else}}B{{/if}}|{{#items | take(1)}}S:{{name}}{{/items}}|{{#items}}I:{{loop.index}}{{/items}}{{/partialdef}}{{#items}}[{{>s}}]{{/items}}")
    add_codegen_case_partial(partial_compare_loop
      "{{#partialdef inner}}{{#if this == \"t1\"}}T{{else}}N{{/if}}:{{#if loop.index == 0}}F{{else}}L{{/if}}:{{#if loop.index1 == 1}}O{{else}}I{{/if}}:{{#if loop.size == 3}}S{{else}}X{{/if}}{{/partialdef}}{{#partialdef outer}}{{>inner}}{{/partialdef}}{{#tags}}[{{>outer}}]{{/tags}}|{{#items}}[{{>outer}}]{{/items}}")
    add_codegen_case_partial(partial_loop_parent
      "{{#partialdef inner}}{{#tags}}{{loop.parent.index}}/{{loop.parent.index1}}/{{/tags}}{{/partialdef}}{{#items}}[{{>inner}}]{{/items}}")
    add_codegen_case_partial(partial_sec_else
      "{{#partialdef p}}P{{/partialdef}}{{#active}}A{{else}}{{>p}}{{/active}}")
    add_codegen_case_partial(partial_error_key
      "{{#partialdef p}}{{loop.foo | upper}}{{/partialdef}}{{#items}}[{{>p}}]{{/items}}")
    add_codegen_case_partial(partial_local_dup
      "{{#partialdef greeting local}}L{{name}}{{/partialdef}}|{{#partialdef greeting}}G{{name}}{{/partialdef}}{{> greeting}}")
    add_codegen_case_partial(partial_local_dup_rev
      "{{#partialdef greeting}}G{{name}}{{/partialdef}}{{#partialdef greeting local}}L{{name}}{{/partialdef}}|{{> greeting}}")
    add_codegen_case_partial(partial_local_only
      "{{#partialdef greeting local}}L{{name}}{{/partialdef}}")
    add_codegen_case_partial(partial_nested_siblings
      "{{#partialdef a}}{{#partialdef x}}X{{/partialdef}}{{> x}}{{/partialdef}}{{#partialdef b}}{{#partialdef y}}Y{{/partialdef}}{{> y}}{{/partialdef}}{{> a}}|{{> b}}")
    add_codegen_case_partial(partial_nested_local
      "{{#partialdef outer}}O[{{#partialdef inner local}}I{{name}}{{/partialdef}}]{{/partialdef}}{{> outer}}")

    # 外部 partial 等を含む .bc からの生成ケース（テスト用ヘルパで .bc を生成）
    add_executable(test_codegen_bcgen
      test_codegen/test_codegen_bcgen.cpp
    )
    target_link_libraries(test_codegen_bcgen PRIVATE injamm)
    target_include_directories(test_codegen_bcgen PRIVATE include test_codegen)
    target_compile_features(test_codegen_bcgen PRIVATE cxx_std_23)
    if(MSVC)
      target_compile_options(test_codegen_bcgen PRIVATE /utf-8)
    endif()
    function(add_codegen_bc_case name mode)
      set(bc ${CG_LIVE_DIR}/case_${name}.bc)
      add_custom_command(OUTPUT ${bc}
        COMMAND $<TARGET_FILE:test_codegen_bcgen> ${mode} ${bc}
        DEPENDS test_codegen_bcgen
        VERBATIM)
      set(out ${CG_LIVE_DIR}/case_${name}.hpp)
      add_custom_command(OUTPUT ${out}
        COMMAND $<TARGET_FILE:injamm_codegen> -i ${bc} -t CaseData
          -p case_${name} -n case_${name} -o ${out}
        DEPENDS injamm_codegen ${bc}
        VERBATIM)
      set(CG_LIVE_HEADERS ${CG_LIVE_HEADERS} ${out} PARENT_SCOPE)
    endfunction()
    add_codegen_bc_case(partial_local_external local_ext)
    add_codegen_bc_case(partial_external_nested external_nested)
    add_codegen_bc_case(partial_null_duplicate null_duplicate)

    function(add_codegen_namespaced_case name tmpl ns prefix)
      set(out ${CG_LIVE_DIR}/case_${name}.hpp)
      add_custom_command(OUTPUT ${out}
        COMMAND $<TARGET_FILE:injamm_codegen> -e "${tmpl}" -t CaseData -p "${prefix}" -n "${ns}" -o ${out}
        DEPENDS injamm_codegen
        VERBATIM)
      set(CG_LIVE_HEADERS ${CG_LIVE_HEADERS} ${out} PARENT_SCOPE)
    endfunction()
    add_codegen_namespaced_case(ns_alpha "{{name}}" codegen_ns_alpha case_ns_alpha)
    add_codegen_namespaced_case(ns_beta  "{{name}}" codegen_ns_beta  case_ns_beta)
    add_codegen_namespaced_case(ns_guard_alpha "{{name}}" codegen_ns_guard_alpha case_ns_guard)
    add_codegen_namespaced_case(ns_guard_beta  "{{name}}" codegen_ns_guard_beta  case_ns_guard)
    add_codegen_namespaced_case(ns_case_lower "{{name}}" codegen_ns_case case_ns_case)
    add_codegen_namespaced_case(ns_case_upper "{{name}}" CODEGEN_NS_CASE case_ns_case)
    add_codegen_namespaced_case(ns_tuple_a "{{name}}" a_b c)
    add_codegen_namespaced_case(ns_tuple_b "{{name}}" a b_c)
    add_codegen_namespaced_case(partial_shared_alpha
      "{{#partialdef shared}}A:{{name}}{{/partialdef}}{{#partialdef alpha}}X:{{name}}{{/partialdef}}{{>shared}}"
      codegen_shared_partial codegen_partial_shared_alpha)
    add_codegen_namespaced_case(partial_shared_beta
      "{{#partialdef shared}}B:{{name}}{{/partialdef}}{{#partialdef beta}}Y:{{name}}{{/partialdef}}{{>shared}}"
      codegen_shared_partial codegen_partial_shared_beta)

    add_executable(test_codegen_live
      test_codegen/test_codegen_live.cpp
      test_codegen/test_codegen_live_partials.cpp
      test_codegen/test_codegen_live_namespaces.cpp
      test_codegen/test_codegen_live_bindings.cpp
      ${CG_LIVE_HEADERS}
    )
    target_link_libraries(test_codegen_live PRIVATE injamm)
    target_include_directories(test_codegen_live PRIVATE include test_codegen ${CG_LIVE_DIR})
    target_compile_features(test_codegen_live PRIVATE cxx_std_23)
    # 生成ヘッダを含むソース全体を -Wall -Wextra -Werror でコンパイルし、
    # codegen 出力の警告退化を回帰として検出する。
    # ライブラリヘッダ由来の既存警告（NSDMI 前の部分初期化、NTTP 用ラムダの
    # set-only 変数等）は既知のため除外対象として明記。
    if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
      target_compile_options(test_codegen_live PRIVATE -Wall -Wextra -Werror
        -Wno-unused-parameter -Wno-unused-but-set-variable -Wno-missing-field-initializers)
    elseif(MSVC)
      target_compile_options(test_codegen_live PRIVATE /utf-8 /bigobj)
    endif()
    add_test(NAME codegen_live_test COMMAND test_codegen_live)

    # Glaze 非依存 AOT 回帰テスト: glaze / enchantum のインクルードパスを意図的に与えず、
    # 生成ヘッダが通常構造体向けに Glaze なしでコンパイル・実行できることを検証する。
    set(CG_NOGLAZE_HDR ${CG_LIVE_DIR}/case_noglaze_smoke.hpp)
    add_custom_command(OUTPUT ${CG_NOGLAZE_HDR}
      COMMAND $<TARGET_FILE:injamm_codegen>
        -e "{{title}}|{{{raw_tag}}}|{{sub.label | upper}}|{{count | add(1)}}|{{#items}}[{{loop.index}}:{{name | upper}}:{{score}}]{{/items}}|{{#if level == 1.0}}Y{{else}}N{{/if}}|{{opt_num}}|{{items.size}}"
        -t NoGlazeData -n generated_noglaze -p render_noglaze -o ${CG_NOGLAZE_HDR}
      DEPENDS injamm_codegen
      VERBATIM)
    add_executable(test_codegen_noglaze
      test_codegen/test_codegen_noglaze.cpp
      ${CG_NOGLAZE_HDR}
    )
    target_include_directories(test_codegen_noglaze PRIVATE include ${CG_LIVE_DIR})
    target_compile_features(test_codegen_noglaze PRIVATE cxx_std_23)
    if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
      target_compile_options(test_codegen_noglaze PRIVATE -Wall -Wextra -Werror
        -Wno-unused-parameter -Wno-unused-but-set-variable -Wno-missing-field-initializers)
    elseif(MSVC)
      target_compile_options(test_codegen_noglaze PRIVATE /utf-8)
    endif()
    add_test(NAME codegen_noglaze_test COMMAND test_codegen_noglaze)
  endif()

  install(
    TARGETS injamm_bc injamm_codegen
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
  )
endif()
