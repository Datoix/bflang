#pragma once

/// @file lowering.hpp
/// AST → IR lowering context (implementation detail; prefer ir.hpp for callers).

#include "bflang/frontend/ast.hpp"
#include "bflang/ir/emitter.hpp"
#include "bflang/ir/frames.hpp"
#include "bflang/ir/ir.hpp"
#include "bflang/ir/scratch.hpp"
#include "bflang/ir/tape_layout.hpp"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace bflang {

struct LocalBinding {
    std::size_t cell = 0;
    std::size_t length = 1;  ///< 1 for scalars; N for `uint8[N]`.
    bool is_mutable = false;
    bool is_array = false;
    TypeName type = TypeName::Uint8;
};

/// Tape cells one scalar of `type` occupies. Arrays use their element count.
[[nodiscard]] constexpr std::size_t cells_for_type(TypeName type) {
    return type == TypeName::Uint16 ? 2 : 1;
}

/// Cells per array element: data, countdown/breadcrumb, carry.
///
/// The walk in `docs/o1-indexing.md` needs the countdown to sit next to the
/// data it selects, so an array is interleaved rather than packed.
inline constexpr std::size_t kArrayStride = 3;

/// Tape cells an array of `length` elements occupies.
[[nodiscard]] constexpr std::size_t array_cells(std::size_t length) {
    return 2 + kArrayStride * (length + 1);  // wall + pad + 3 per element; +1 guard element
}


[[nodiscard]] bool is_numeric_literal(ExpressionKind kind);

/// Reject a local declaration / `for`-init shape the lowering cannot hold.
///
/// The `main` planner and the callee planner must agree on these rules, so both
/// call this instead of carrying their own copies. They had already drifted:
/// the `for`-init rule was enforced for `main` and silently skipped for callees.
///
/// @param type          Declared scalar type, or array element type.
/// @param array_length  0 for a scalar, `N` for `uint8[N]`.
/// @param kind          `Declaration` or `For`; the loop variable is stricter.
/// @return Diagnostic text to emit, or nullptr when the declaration is valid.
[[nodiscard]] const char* local_declaration_error(TypeName type,
                                                  std::size_t array_length,
                                                  StatementKind kind);

;

;

;

;

/// One AST → IR run: shared tape, one instruction stream, stack calls.
struct LoweringContext {
    /// `frames` holds references into this object, so `emitter` / `tape` /
    /// `scratch` are declared first and the context is constructed here rather
    /// than default-initialised and patched from outside.
    LoweringContext(
        Diagnostics& diagnostics_in, const Program& program_in,
        std::unordered_map<std::string, const FunctionDefinition*> functions_in)
        : diagnostics(diagnostics_in),
          program(program_in),
          functions(std::move(functions_in)),
          frames{emitter, tape, scratch} {}

    Diagnostics& diagnostics;
    const Program& program;
    std::unordered_map<std::string, const FunctionDefinition*> functions;
    std::unordered_map<std::string, LocalBinding> locals;
    /// Call-graph cycle members — these use the stack dispatch, not inlining.
    std::unordered_set<std::string> recursive_functions;
    /// Guards against cycles while inlining acyclic helpers.
    std::unordered_set<std::string> inlining;
    Emitter emitter;
    TapeLayout tape;
    Scratch scratch;
    Frames frames;
    std::size_t loop_depth = 0;
    /// Emit array bounds guards (see `CompileOptions::bounds_check`).
    bool bounds_check = true;

    /// True while lowering a recursive function body into a dispatch block.
    bool inside_stack_function = false;
    /// Position of the statement or expression being lowered. `emit_error` reads
    /// it, so a semantic error can name a line instead of only a message.
    SourceLocation current_location{};

    void is_zero_into(std::size_t cell, std::size_t dest);
    /// `dest = (cell == 0)` with no intermediate copy (index scans).
    void is_zero_into_direct(std::size_t cell, std::size_t dest);
    void invert_bool(std::size_t cell);
    [[nodiscard]] bool load_uint8(const Expression& expression,
                                  std::size_t dest);
    [[nodiscard]] std::size_t arith_dest_cell(std::size_t preferred) const;
    void emit_division_iteration(std::size_t quot_cell);
    void less_than_into(std::size_t a_cell, std::size_t b_cell,
                        std::size_t dest);
    [[nodiscard]] std::optional<LocalBinding> lookup_binding(
        const std::string& name);
    /// Evaluate a runtime index into the 16-bit countdown the scans use.
    [[nodiscard]] bool load_index_countdown(const Expression& index);
    /// True when an access needs the 16-bit scan rather than the byte scan.
    [[nodiscard]] bool index_needs_wide_scan(const Expression& index,
                                             std::size_t length) const;
    /// Report an error at `current_location`.
    void emit_error(std::string_view message);

    // ----- uint16 (two-cell) values ----------------------------------------
    //
    // A `uint16` lives in two little-endian cells: `lo`, then `hi`.

    /// Evaluate `expression` into a destination of type `type`. This is the
    /// typed entry point: it decides how many cells the value needs and rejects
    /// narrowing. `uint8` destinations behave exactly like `eval_into`.
    [[nodiscard]] bool eval_into_as(const Expression& expression,
                                    std::size_t dest_cell, TypeName type);
    /// True when the expression's value occupies two cells.
    [[nodiscard]] bool holds_uint16(const Expression& expression) const;
    void copy_uint16(std::size_t from_cell, std::size_t to_cell);
    void set_uint16_immediate(std::size_t dest_cell, std::uint32_t value);
    /// `dest_cell` pair = byte in `source_cell`, high byte cleared.
    void zero_extend_into(std::size_t source_cell, std::size_t dest_cell);
    /// `dest_cell` (bool) = 1 when both cells of the pair are zero.
    void zero_uint16_into(std::size_t value_cell, std::size_t dest_cell);
    /// `dest_cell` pair += or -= `source_cell` pair (mod 65536).
    void uint16_add_into(std::size_t dest_cell, std::size_t source_cell);
    void uint16_subtract_into(std::size_t dest_cell, std::size_t source_cell);
    /// `dest_cell` (bool) = dest || flag.
    void or_flag_into(std::size_t flag_cell, std::size_t dest_cell);
    /// `dest_cell` pair -= 1 (mod 65536).
    void decrement_uint16(std::size_t dest_cell);
    /// `dest_cell` pair += 1 (mod 65536).
    void increment_uint16(std::size_t dest_cell);
    /// `dest_cell` pair *= `source_cell` pair (mod 65536); `source_cell` is
    /// consumed. Repeated addition: O(value) runtime, constant code size.
    void uint16_multiply_into(std::size_t dest_cell, std::size_t source_cell);
    /// `dividend_cell` pair becomes the quotient, `remainder_cell` the
    /// remainder, for `dividend / divisor`. `divisor_cell` is consumed.
    void uint16_divide_into(std::size_t dividend_cell, std::size_t divisor_cell,
                            std::size_t remainder_cell);
    /// True when the pair in `value_cell` is nonzero.
    void uint16_is_nonzero_into(std::size_t value_cell, std::size_t dest_cell);
    /// Emit the pair in `value_cell` as decimal text (no newline). Leading
    /// zeros are suppressed; zero prints as `0`. `value_cell` is preserved.
    void print_uint16(std::size_t value_cell);
    [[nodiscard]] bool eval_uint16_mul(const Expression& expression,
                                       std::size_t dest_cell);
    [[nodiscard]] bool eval_uint16_div_or_mod(const Expression& expression,
                                              std::size_t dest_cell,
                                              bool modulo);
    [[nodiscard]] bool eval_uint16_add_or_sub(const Expression& expression,
                                              std::size_t dest_cell,
                                              bool subtract);
    [[nodiscard]] bool eval_uint16_compare(const Expression& expression,
                                           std::size_t dest_cell);
    [[nodiscard]] bool is_uint8_operand(const Expression& expression);
    [[nodiscard]] bool expression_ok(const Expression& expression);
    [[nodiscard]] bool eval_into(const Expression& expression,
                                 std::size_t dest_cell);
    [[nodiscard]] bool lower_statements(const std::vector<Statement>& statements);
    [[nodiscard]] bool lower_statement(const Statement& statement);

    // ----- expressions -----------------------------------------------------

    [[nodiscard]] bool eval_compare(const Expression& expression,
                                    std::size_t dest_cell);
    [[nodiscard]] bool eval_add_or_sub(const Expression& expression,
                                       std::size_t dest_cell, bool subtract);
    [[nodiscard]] bool eval_mul(const Expression& expression,
                                std::size_t dest_cell);
    [[nodiscard]] bool eval_div_or_mod(const Expression& expression,
                                       std::size_t dest_cell, bool modulo);
    /// BF stand-in for `bit = value & 1; value >>= 1`. Uses work1 / zero_probe / secondary_arm.
    void take_lowest_bit_and_halve(std::size_t value_cell, std::size_t bit_cell);
    /// Combine left bit (`index_flag`) with right bit (`work0`) into `work0` (0/1).
    [[nodiscard]] bool combine_bitwise_bits(ExpressionKind kind);
    /// If `work0` is set, clear it and add `weight_cell` into `bit_acc`.
    void add_bit_weight_if_set(std::size_t weight_cell);
    [[nodiscard]] bool eval_bitwise(const Expression& expression,
                                    std::size_t dest_cell);
    /// Fold `<<`/`>>` when both sides are byte literals; count ≥ 8 → 0.
    [[nodiscard]] bool fold_shift_literals(ExpressionKind kind,
                                           const Expression& left,
                                           const Expression& right,
                                           std::size_t dest_cell);
    void shift_left_one(std::size_t value_cell);
    void shift_right_one(std::size_t value_cell);
    [[nodiscard]] bool eval_shift(const Expression& expression,
                                  std::size_t dest_cell);
    /// Ones' complement into `dest_cell` (`255 - value`); literal fold when possible.
    [[nodiscard]] bool eval_bit_not(const Expression& expression,
                                    std::size_t dest_cell);
    [[nodiscard]] bool eval_and(const Expression& expression,
                                std::size_t dest_cell);
    [[nodiscard]] bool eval_or(const Expression& expression,
                               std::size_t dest_cell);
    [[nodiscard]] bool eval_index(const Expression& expression,
                                  std::size_t dest_cell);
    [[nodiscard]] bool store_index(const std::string& name,
                                   const Expression& index,
                                   const Expression& value);
    /// As above, with the value already evaluated into `value_cell`. Used by
    /// `read a[i];`, where the byte arrives straight from stdin.
    [[nodiscard]] bool store_index_from_cell(const std::string& name,
                                             const Expression& index,
                                             std::size_t value_cell);
    [[nodiscard]] bool eval_call(const Expression& expression,
                                 std::size_t dest_cell, bool allow_void);
    [[nodiscard]] bool lower_assignment(const Statement& statement);
    [[nodiscard]] bool lower_declaration(const Statement& statement);
    [[nodiscard]] bool lower_while(
        const Expression& condition, const std::vector<Statement>& body,
        const std::function<bool()>* after_body = nullptr);
    [[nodiscard]] bool lower_while_on_stack(
        const Expression& condition, const std::vector<Statement>& body,
        const std::function<bool()>* after_body);
    [[nodiscard]] bool lower_while_with_loops(
        const Expression& condition, const std::vector<Statement>& body,
        const std::function<bool()>* after_body);
    [[nodiscard]] bool lower_if(const Statement& statement);
    [[nodiscard]] bool lower_if_on_stack(const Statement& statement);
    [[nodiscard]] bool lower_if_with_loops(const Statement& statement);
    [[nodiscard]] bool lower_for(const Statement& statement);
    [[nodiscard]] bool lower_print(const Statement& statement);
    [[nodiscard]] bool lower_read(const Statement& statement);
    [[nodiscard]] bool lower_break();
    [[nodiscard]] bool lower_continue();
    /// Run `statement` only if neither break nor continue is pending (loop bodies).
    [[nodiscard]] bool lower_statement_unless_skipped(const Statement& statement);

    [[nodiscard]] bool bind_call_argument(const Parameter& parameter,
                                          const Expression& argument,
                                          std::size_t park_cell);
    [[nodiscard]] bool bind_call_arguments(
        const FunctionDefinition& callee, const std::vector<Expression>& args,
        const std::vector<std::size_t>& scalar_parks);
    [[nodiscard]] bool plan_callee_locals(const std::vector<Statement>& statements);

    // ----- call stack (ir_frame / ir_dispatch / ir_call) --------------------

    void save_active_frame_to_stack();
    void restore_active_frame_from_stack();
    void emit_return_from_stack_function();
    void emit_dispatch_loop();
    [[nodiscard]] bool lower_stack_functions();
    [[nodiscard]] bool lower_stack_function_body(const FunctionDefinition& function);
    [[nodiscard]] bool emit_stack_call(const Expression& call,
                                       std::size_t continuation_id,
                                       bool allow_void);
    [[nodiscard]] bool emit_main_call(const Expression& call,
                                      std::size_t dest_cell, bool allow_void);
    [[nodiscard]] bool lower_call_binding(const Expression& call,
                                          std::size_t dest_cell,
                                          bool allow_void);
};

void collect_main_locals(const std::vector<Statement>& statements,
                         std::unordered_map<std::string, LocalBinding>& planned,
                         std::size_t& next_cell, Diagnostics& diagnostics,
                         bool& ok);

[[nodiscard]] std::unordered_set<std::string> find_recursive_functions(
    const std::unordered_map<std::string, const FunctionDefinition*>& functions);

[[nodiscard]] std::size_t max_frame_stride(
    const std::unordered_map<std::string, const FunctionDefinition*>& functions,
    const std::unordered_set<std::string>& recursive_functions);

[[nodiscard]] std::size_t count_local_cells(const FunctionDefinition& function);
[[nodiscard]] std::size_t count_scalar_params(const FunctionDefinition& function);

}  // namespace bflang
