#pragma once

/// @file lowering.hpp
/// AST → IR lowering context (implementation detail; prefer ir.hpp for callers).

#include "bflang/frontend/ast.hpp"
#include "bflang/ir/ir.hpp"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace bflang {

struct LocalBinding {
    std::size_t cell = 0;
    std::size_t length = 1;  ///< 1 for scalars; N for `uint8[N]`.
    bool is_mutable = false;
    bool is_array = false;
    TypeName type = TypeName::Uint8;
};


[[nodiscard]] bool is_byte_literal(ExpressionKind kind);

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

struct TapeLayout {
    std::size_t result_cell = 0;  ///< Main return value (always 0).
    std::size_t frame_base = 0;   ///< Active frame window (non-main locals).

    std::size_t depth_cell = 0;
    std::size_t fn_id_cell = 0;
    std::size_t return_cell = 0;
    std::size_t stack_base = 0;
    std::size_t frame_stride = 0;
    std::size_t max_call_depth = kMaxCallDepth;

    // Compiler temps (not source locals). Nested helpers may clobber work*/arith*.
    std::size_t copy_temp = 0;       ///< CopyCell/AddCell only — do not park values here.
    std::size_t work0 = 0;           ///< General temp (add RHS, compare operand, …).
    std::size_t work1 = 0;           ///< General temp (compare RHS, div copy, …).
    std::size_t work2 = 0;           ///< General temp (is_zero / invert_bool, …).
    std::size_t arith_counter = 0;   ///< Mul loop count / div remainder / bitwise left copy.
    std::size_t arith_operand = 0;   ///< Mul factor / div divisor / bitwise right copy.
    std::size_t division_latch = 0;  ///< Div outer loop; bitwise current bit weight (`1 << bit`).
    std::size_t bit_acc = 0;         ///< Bitwise `&` `|` `^` accumulator (avoids scratch aliases).
    std::size_t condition_cell = 0;  ///< if/while/for condition (0/1).
    std::size_t secondary_arm = 0;   ///< Else / short-circuit / compare / bitwise arm.
    std::size_t zero_probe = 0;      ///< Disposable copy for zero-tests.
    std::size_t break_flag = 0;      ///< Set by break; loop recheck clears condition.
    std::size_t continue_flag = 0;   ///< Set by continue; skip rest of body, then step/recheck.
    std::size_t statement_gate = 0;  ///< 1 while body stmts should still run (not broken/continued).
    std::size_t index_flag = 0;      ///< Match flag in variable-index scan / bitwise left bit.
    std::size_t dispatch_flag = 0;   ///< Nonzero while the call dispatch loop should run.
    /// Absolute parking for scalar args while saving the active frame.
    std::size_t arg_park_base = 0;
};

/// Assign every scratch cell from `base` upward, in declaration order.
///
/// Scratch cells are compiler temporaries, never source locals. Numbering them
/// by hand invited aliasing bugs — two features quietly sharing one cell — so
/// one counter assigns them and a test pins the numbering.
void assign_scratch_cells(TapeLayout& tape, std::size_t base);

/// One basic block in the call-stack dispatch loop.
struct DispatchBlock {
    std::size_t id = 0;
    std::vector<IrInstruction> instructions;
};

/// One AST → IR run: shared tape, one instruction stream, stack calls.
struct LoweringContext {
    Diagnostics& diagnostics;
    const Program& program;
    std::unordered_map<std::string, const FunctionDefinition*> functions;
    std::unordered_map<std::string, LocalBinding> locals;
    /// Call-graph cycle members — these use the stack dispatch, not inlining.
    std::unordered_set<std::string> recursive_functions;
    /// Guards against cycles while inlining acyclic helpers.
    std::unordered_set<std::string> inlining;
    IrModule module;
    TapeLayout tape;
    std::size_t frame_ptr = 0;
    /// Offset from `tape.arg_park_base` of the next free argument-parking cell.
    /// A call reserves its window *before* evaluating arguments, so a call
    /// nested inside an argument (`f(g(1))`) parks above it instead of
    /// overwriting cells this call is still filling.
    std::size_t arg_park_cursor = 0;
    std::size_t loop_depth = 0;

    /// True while lowering a recursive function body into a dispatch block.
    bool inside_stack_function = false;
    /// Next free dispatch block id (0 reserved for “leave dispatch”).
    std::size_t next_block_id = 1;
    /// Function name → entry block id.
    std::unordered_map<std::string, std::size_t> function_entry_id;
    /// All dispatch blocks (entry + continuations).
    std::vector<DispatchBlock> dispatch_blocks;
    /// Instruction sink while building a block; null → `module.instructions`.
    std::vector<IrInstruction>* block_sink = nullptr;

    void emit(IrInstruction instruction);
    void go_to(std::size_t cell);
    void clear();
    void add_immediate(std::uint8_t value);
    void sub_immediate(std::uint8_t value);
    void set_immediate(std::size_t cell, std::uint8_t value);
    void copy_cell(std::size_t from, std::size_t to);
    void add_cell(std::size_t from, std::size_t to);
    void loop_open();
    void loop_close();
    void subtract_into(std::size_t amount_cell, std::size_t target);
    void is_zero_into(std::size_t cell, std::size_t dest);
    void invert_bool(std::size_t cell);
    [[nodiscard]] bool load_uint8(const Expression& expression,
                                  std::size_t dest);
    [[nodiscard]] std::size_t arith_dest_cell(std::size_t preferred) const;
    void emit_division_iteration(std::size_t quot_cell);
    void less_than_into(std::size_t a_cell, std::size_t b_cell,
                        std::size_t dest);
    [[nodiscard]] std::optional<LocalBinding> lookup_binding(
        const std::string& name);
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

    [[nodiscard]] std::size_t allocate_block_id();
    void begin_block(std::size_t dispatch_block_id);
    void end_block();
    /// Write `tape.fn_id_cell` so the dispatch loop runs `dispatch_block_id` next.
    void set_next_dispatch_block(std::size_t dispatch_block_id);
    /// Default to `when_zero_block`; if `condition_cell` is nonzero, switch to
    /// `when_nonzero_block` and clear the condition (BF loop, balanced in-block).
    void branch_on_condition_cell(std::size_t when_nonzero_block,
                                  std::size_t when_zero_block);
    void copy_cells(std::size_t from_base, std::size_t to_base,
                    std::size_t count);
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
