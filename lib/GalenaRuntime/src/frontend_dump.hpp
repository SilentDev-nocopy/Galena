#pragma once

// Frontend dump helpers for the PC CLI (--dump-tokens, --dump-ast). The format
// matches the Resiris CLI's frontend visibility output so the same .resy file
// produces the same token/AST representation in both projects.

#include <cctype>
#include <memory>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "System/ast.hpp"
#include "System/parser.hpp"
#include "System/token.hpp"
#include "System/value.hpp"

namespace galena {

namespace detail {

inline std::string py_quote(const std::string& value) {
    std::string out = "'";
    for (char ch : value) {
        switch (ch) {
            case '\'': out += "\\'"; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n"; break;
            case '\t': out += "\\t"; break;
            case '\r': out += "\\r"; break;
            default: out.push_back(ch); break;
        }
    }
    out += "'";
    return out;
}

class AstDumper {
public:
    std::string dump(const resiris::Program& program) {
        std::string out = "{";
        out += py_quote("statements") + ": [";
        for (std::size_t i = 0; i < program.statements.size(); ++i) {
            if (i != 0) {
                out += ", ";
            }
            out += statement(program.statements[i]);
        }
        out += "]}";
        return out;
    }

private:
    using Field = std::pair<std::string, std::string>;

    // The prototype dumps `asdict(node)`, so no node class name is included.
    static std::string object(const std::string&, const std::vector<Field>& fields) {
        std::string out = "{";
        for (std::size_t i = 0; i < fields.size(); ++i) {
            if (i != 0) {
                out += ", ";
            }
            out += py_quote(fields[i].first) + ": " + fields[i].second;
        }
        out += "}";
        return out;
    }

    static std::string q(const std::string& value) { return py_quote(value); }

    static std::string block(const resiris::StmtList& statements) {
        std::string out = "[";
        for (std::size_t i = 0; i < statements.size(); ++i) {
            if (i != 0) {
                out += ", ";
            }
            out += statement(statements[i]);
        }
        out += "]";
        return out;
    }

    static std::string array(const std::vector<std::string>& values) {
        std::string out = "[";
        for (std::size_t i = 0; i < values.size(); ++i) {
            if (i != 0) {
                out += ", ";
            }
            out += q(values[i]);
        }
        out += "]";
        return out;
    }

    static std::string value(const resiris::Value& v) {
        switch (v.type) {
            case resiris::Value::Type::Bool: return v.bool_value ? "True" : "False";
            case resiris::Value::Type::Int: return std::to_string(v.int_value);
            case resiris::Value::Type::Float: return resiris::float_to_string(v.float_value);
            case resiris::Value::Type::String: return q(v.string_value);
            default: return "None";
        }
    }

    static std::string statement(const resiris::StmtPtr& node) {
        switch (node->kind) {
            case resiris::StmtKind::Include:
                return object("Include", {
                    {"modules", array(std::static_pointer_cast<resiris::Include>(node)->modules)},
                });
            case resiris::StmtKind::Declaration: {
                auto s = std::static_pointer_cast<resiris::Declaration>(node);
                return object("Declaration", {
                    {"kind", q(s->kind)},
                    {"name", q(s->name)},
                    {"type_name", q(s->type_name)},
                    {"value", s->value ? expression(s->value) : "None"},
                });
            }
            case resiris::StmtKind::FunctionDef: {
                auto s = std::static_pointer_cast<resiris::FunctionDef>(node);
                return object("FunctionDef", {
                    {"name", q(s->name)},
                    {"parameters", array(s->parameters)},
                    {"body", block(s->body)},
                });
            }
            case resiris::StmtKind::LifecycleDef: {
                auto s = std::static_pointer_cast<resiris::LifecycleDef>(node);
                return object("LifecycleDef", {
                    {"name", q(s->name)},
                    {"parameter_name", s->parameter_name ? q(*s->parameter_name) : "None"},
                    {"body", block(s->body)},
                });
            }
            case resiris::StmtKind::IfStmt: {
                auto s = std::static_pointer_cast<resiris::IfStmt>(node);
                std::string elifs = "[";
                for (std::size_t i = 0; i < s->elif_blocks.size(); ++i) {
                    if (i != 0) {
                        elifs += ", ";
                    }
                    elifs += "(" + expression(s->elif_blocks[i].first) + ", " +
                             block(s->elif_blocks[i].second) + ")";
                }
                elifs += "]";
                return object("IfStmt", {
                    {"condition", expression(s->condition)},
                    {"body", block(s->body)},
                    {"elif_blocks", elifs},
                    {"else_body", s->else_body.empty() ? "None" : block(s->else_body)},
                });
            }
            case resiris::StmtKind::ReturnStmt: {
                auto s = std::static_pointer_cast<resiris::ReturnStmt>(node);
                return object("ReturnStmt", {
                    {"value", s->value ? expression(s->value) : "None"},
                });
            }
            case resiris::StmtKind::PassStmt:
                return object("PassStmt", {});
            case resiris::StmtKind::PrintCmdStmt: {
                auto s = std::static_pointer_cast<resiris::PrintCmdStmt>(node);
                return object("PrintCmdStmt", {{"expression", expression(s->expression)}});
            }
            case resiris::StmtKind::Assignment: {
                auto s = std::static_pointer_cast<resiris::Assignment>(node);
                return object("Assignment", {
                    {"target", q(s->target)},
                    {"operator", q(s->op)},
                    {"value", expression(s->value)},
                });
            }
            case resiris::StmtKind::ExpressionStmt: {
                auto s = std::static_pointer_cast<resiris::ExpressionStmt>(node);
                return object("ExpressionStmt", {{"expression", expression(s->expression)}});
            }
            case resiris::StmtKind::MatStmt: {
                auto s = std::static_pointer_cast<resiris::MatStmt>(node);
                std::string cases = "[";
                for (std::size_t i = 0; i < s->cases.size(); ++i) {
                    if (i != 0) {
                        cases += ", ";
                    }
                    const auto& c = s->cases[i];
                    cases += object("MatCase", {
                        {"value", value(c.value)},
                        {"body", block(c.body)},
                        {"type_case", c.type_case ? "True" : "False"},
                    });
                }
                cases += "]";
                return object("MatStmt", {
                    {"value", expression(s->value)},
                    {"cases", cases},
                    {"else_body", s->else_body.empty() ? "None" : block(s->else_body)},
                });
            }
        }
        return "None";
    }

    static std::string expression(const resiris::ExprPtr& node) {
        switch (node->kind) {
            case resiris::ExprKind::Literal:
                return object("Literal", {
                    {"value", value(std::static_pointer_cast<resiris::Literal>(node)->value)},
                });
            case resiris::ExprKind::Name:
                return object("Name", {
                    {"name", q(std::static_pointer_cast<resiris::Name>(node)->name)},
                });
            case resiris::ExprKind::Unary: {
                auto e = std::static_pointer_cast<resiris::UnaryExpr>(node);
                return object("UnaryExpr", {
                    {"operator", q(e->op)},
                    {"operand", expression(e->operand)},
                });
            }
            case resiris::ExprKind::Binary: {
                auto e = std::static_pointer_cast<resiris::BinaryExpr>(node);
                return object("BinaryExpr", {
                    {"left", expression(e->left)},
                    {"operator", q(e->op)},
                    {"right", expression(e->right)},
                });
            }
            case resiris::ExprKind::Call: {
                auto e = std::static_pointer_cast<resiris::CallExpr>(node);
                std::string args = "[";
                for (std::size_t i = 0; i < e->arguments.size(); ++i) {
                    if (i != 0) {
                        args += ", ";
                    }
                    args += expression(e->arguments[i]);
                }
                args += "]";
                return object("CallExpr", {
                    {"function", expression(e->function)},
                    {"arguments", args},
                });
            }
            case resiris::ExprKind::ObjectAccess: {
                auto e = std::static_pointer_cast<resiris::ObjectAccessExpr>(node);
                return object("ObjectAccessExpr", {
                    {"target", expression(e->target)},
                    {"member_name", q(e->member_name)},
                });
            }
            case resiris::ExprKind::ModuleAccess: {
                auto e = std::static_pointer_cast<resiris::ModuleAccessExpr>(node);
                return object("ModuleAccessExpr", {
                    {"module_name", q(e->module_name)},
                    {"member_name", q(e->member_name)},
                });
            }
            case resiris::ExprKind::ModuleConstantAccess: {
                auto e = std::static_pointer_cast<resiris::ModuleConstantAccessExpr>(node);
                return object("ModuleConstantAccessExpr", {
                    {"module_name", q(e->module_name)},
                    {"constant_name", q(e->constant_name)},
                });
            }
            case resiris::ExprKind::TypeConversion: {
                auto e = std::static_pointer_cast<resiris::TypeConversionExpr>(node);
                return object("TypeConversionExpr", {
                    {"value", expression(e->value)},
                    {"target_type", e->target_type ? q(*e->target_type) : "None"},
                });
            }
            case resiris::ExprKind::FunctionalObjectDef: {
                auto e = std::static_pointer_cast<resiris::FunctionalObjectDef>(node);
                return object("FunctionalObjectDef", {
                    {"parameters", array(e->parameters)},
                    {"body", block(e->body)},
                });
            }
        }
        return "None";
    }
};

} // namespace detail

inline std::string dump_tokens(const std::vector<resiris::Token>& tokens) {
    std::ostringstream out;
    out << "\n<TOKENS>\n";
    for (const auto& token : tokens) {
        out << "Token(" << resiris::token_type_name(token.type) << ", "
            << resiris::python_repr(token.value) << ", "
            << token.line << ":" << token.column << ")\n";
    }
    return out.str();
}

inline std::string dump_ast(const resiris::Program& program) {
    detail::AstDumper dumper;
    return std::string("\n<AST>\n") + dumper.dump(program) + "\n";
}

} // namespace galena
