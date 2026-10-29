#include "bflang/ir/ir.hpp"

namespace bflang {

std::optional<IrModule> lower_to_ir(const Ast& ast, Diagnostics& diagnostics) {
    if (ast.functions.size() != 1) {
        diagnostics.emit(DiagnosticSeverity::Error, {},
                         "expected exactly one function");
        return std::nullopt;
    }

    const FunctionAst& fn = ast.functions.front();
    if (fn.name != "main") {
        diagnostics.emit(DiagnosticSeverity::Error, {},
                         "entry function must be named main");
        return std::nullopt;
    }
    if (fn.return_type != TypeAst::Uint8) {
        diagnostics.emit(DiagnosticSeverity::Error, {},
                         "main must return uint8");
        return std::nullopt;
    }
    if (fn.body.kind != ExprKind::Uint8Lit) {
        diagnostics.emit(DiagnosticSeverity::Error, {},
                         "main body must be a uint8 literal");
        return std::nullopt;
    }

    IrModule module;
    module.ops.push_back(
        IrOp{IrOpKind::SetCellImm, 0, fn.body.uint8_value});
    return module;
}

}  // namespace bflang
