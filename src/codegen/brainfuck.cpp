#include "bflang/codegen/brainfuck.hpp"

namespace bflang {

std::string generate_brainfuck(const IrModule& module) {
    std::string out;
    for (const IrOp& op : module.ops) {
        switch (op.kind) {
            case IrOpKind::SetCellImm:
                // Tape starts at cell 0 with value 0; only cell 0 supported now.
                if (op.cell != 0) {
                    continue;
                }
                out.append(static_cast<std::size_t>(op.value), '+');
                break;
        }
    }
    return out;
}

}  // namespace bflang
