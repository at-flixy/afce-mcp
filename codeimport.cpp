#include "codeimport.h"

#include <QCoreApplication>
#include <QDomDocument>
#include <QRegularExpression>
#include <QScopedValueRollback>
#include <QVector>
#include <memory>
#include <tree_sitter/api.h>

extern "C" {
const TSLanguage *tree_sitter_cpp();
const TSLanguage *tree_sitter_python();
const TSLanguage *tree_sitter_javascript();
}

namespace CodeImport {
namespace {
QString tr(const char *s) { return QCoreApplication::translate("CodeImport", s); }

QString detect(const QString &source)
{
    // Only choose the grammar here. All control flow is read from the syntax tree.
    static const QRegularExpression python(
        R"((?m)^\s*(?:(?:async\s+)?def\s+\w+|(?:if|elif|for|while|class|else|try|with|except|match)\b[^\n]*:\s*(?:[^/]|$)|from\s+\S+\s+import\b|import\s+\w+|print\s*\()|\binput\s*\()");
    static const QRegularExpression js(
        R"((?m)^\s*(?:(?:export\s+)?(?:async\s+)?function\b|(?:let|var)\s+\w+|(?:export\s+)?const\s+[\w$]+\s*=)|=>|===|!==|\bconsole\s*\.\s*\w+\s*\(|\bfor\s*\(\s*(?:let|var|const)\s+\w+\s+(?:of|in)\b|\bfor\s*\(\s*(?:let|var)\s+)");
    static const QRegularExpression cpp(
        R"((?m)^\s*(?:#\s*(?:include|define)|using\s+namespace|(?:unsigned\s+|signed\s+|const\s+|static\s+)*(?:int|void|bool|float|double|long|auto|char|short|string)\s+)|\bstd::|\b(?:cin\s*>>|cout\s*<<)|\bfor\s*\([^\n)]*:[^\n)]*\))");
    if (cpp.match(source).hasMatch()) return "cpp";
    if (js.match(source).hasMatch()) return "js";
    if (python.match(source).hasMatch()) return "py";
    return source.contains(';') || source.contains('{') ? "cpp" : "py";
}

using Nodes = QVector<TSNode>;
using Tree = std::unique_ptr<TSTree, decltype(&ts_tree_delete)>;
bool valid(TSNode n) { return !ts_node_is_null(n); }
QByteArray type(TSNode n) { return valid(n) ? QByteArray(ts_node_type(n)) : QByteArray(); }
TSNode field(TSNode n, const char *key)
{
    return valid(n) ? ts_node_child_by_field_name(n, key, qstrlen(key)) : TSNode{};
}
Nodes children(TSNode n)
{
    Nodes result;
    if (!valid(n)) return result;
    for (uint32_t i = 0; i < ts_node_named_child_count(n); ++i) {
        auto child = ts_node_named_child(n, i);
        if (!ts_node_is_extra(child)) result.append(child);
    }
    return result;
}

TSNode firstError(TSNode node)
{
    while (ts_node_has_error(node) && !ts_node_is_error(node) && !ts_node_is_missing(node)) {
        TSNode child = {};
        for (uint32_t i = 0; i < ts_node_child_count(node); ++i) {
            auto candidate = ts_node_child(node, i);
            if (ts_node_has_error(candidate)) { child = candidate; break; }
        }
        if (!valid(child)) break;
        node = child;
    }
    return node;
}

struct Unit {
    QString name;
    QString signature;
    Nodes body;
    bool expression = false;
};

class Importer {
    Result result;
    QByteArray bytes;
    int offset = 0;
    QDomDocument doc{"AFC"};
    QVector<Unit> units;
    Nodes globals;
    QVector<bool> loopJumps;
    int switchLevel = -1;

    int line(TSNode node) const { return qMax(1, int(ts_node_start_point(node).row) + 1 - offset); }
    QString slice(uint32_t start, uint32_t end) const {
        return QString::fromUtf8(bytes.constData() + start, int(end - start)).trimmed();
    }
    QString text(TSNode n) const {
        return valid(n) ? slice(ts_node_start_byte(n), ts_node_end_byte(n)) : QString();
    }
    QString condition(TSNode n) const {
        QString value = text(n);
        if (type(n) == "condition_clause" || type(n) == "parenthesized_expression")
            return value.mid(1, value.size() - 2).trimmed();
        return value;
    }
    void fail(TSNode n, const QString &message) {
        if (result.error.isEmpty()) {
            result.error = message;
            result.errorLine = line(n);
        }
    }
    void collect(TSNode n, int depth);
    QDomElement add(QDomElement parent, const QString &tag, TSNode n);
    bool sequence(QDomElement branch, const Nodes &nodes, int depth);
    bool statement(QDomElement branch, TSNode n, int depth);
    bool decision(QDomElement branch, TSNode n, const Nodes &alternatives, int depth);
    bool selection(QDomElement branch, TSNode n, int depth);
    void returnValue(QDomElement branch, TSNode value, int depth);
    void simple(QDomElement branch, TSNode n);
public:
    Result run(const QString &source, const QString &language, int selected);
};

void Importer::collect(TSNode n, int depth)
{
    if (depth > 48) { fail(n, tr("Nesting is too deep.")); return; }
    auto t = type(n);
    if (t == "preproc_include" || t == "using_declaration" || t == "import_statement" ||
        t == "import_from_statement" || t == "hash_bang_line" || t == "access_specifier" ||
        t == "type_definition" || t == "empty_statement") return;

    if (t == "namespace_definition" || t == "class_specifier" || t == "struct_specifier" ||
        t == "class_definition" || t == "class_declaration" || t == "linkage_specification") {
        for (auto child : children(field(n, "body"))) collect(child, depth + 1);
        return;
    }
    if (t == "template_declaration" || t == "decorated_definition" || t == "export_statement") {
        auto parts = children(n);
        if (!parts.isEmpty()) collect(parts.last(), depth + 1);
        return;
    }

    TSNode func = n;
    TSNode name = field(n, "name");
    if (t == "function_definition" && result.language == "cpp") {
        name = field(n, "declarator");
        while (valid(field(name, "declarator"))) name = field(name, "declarator");
    } else if (t == "lexical_declaration" || t == "variable_declaration" || t == "declaration") {
        auto declarator = field(n, "declarator");
        if (!valid(declarator)) declarator = children(n).value(0);
        if (type(declarator) == "function_declarator") return; // C/C++ prototype
        func = field(declarator, "value");
        name = field(declarator, "name");
        if (!valid(name)) name = field(declarator, "declarator");
    }
    auto kind = type(func);
    if (kind == "function_definition" || kind == "function_declaration" ||
        kind == "function_expression" || kind == "arrow_function" || kind == "method_definition" ||
        kind == "lambda_expression" || kind == "generator_function_declaration") {
        auto body = field(func, "body");
        if (!valid(body)) { fail(n, tr("Function body expected.")); return; }
        QString signature = slice(ts_node_start_byte(n), ts_node_start_byte(body));
        bool expr = kind == "arrow_function" && type(body) != "statement_block";
        units.append({text(name), signature, {body}, expr});
        return;
    }
    if (depth == 0) globals.append(n);
}

QDomElement Importer::add(QDomElement parent, const QString &tag, TSNode n)
{
    if (tag != "branch") {
        if (++result.blockCount > 500) {
            fail(n, tr("More than 500 blocks. Select a smaller fragment."));
            return {};
        }
    }
    auto el = doc.createElement(tag);
    if (tag != "branch") el.setAttribute("line", line(n));
    parent.appendChild(el);
    return el;
}

// True means that every path out of this sequence jumps elsewhere.
bool Importer::sequence(QDomElement branch, const Nodes &nodes, int depth)
{
    bool stopped = false;
    for (auto n : nodes) {
        if (!result.error.isEmpty()) return false;
        if (stopped) {
            result.warnings << tr("Unreachable code skipped at line %1.").arg(line(n));
            break;
        }
        stopped = statement(branch, n, depth);
    }
    return stopped;
}

bool Importer::decision(QDomElement branch, TSNode n, const Nodes &alternatives, int depth)
{
    if (depth > 48) { fail(n, tr("Nesting is too deep.")); return false; }
    auto choice = add(branch, "if", n);
    choice.setAttribute("cond", condition(field(n, "condition")));
    auto yes = add(choice, "branch", n);
    auto no = add(choice, "branch", n);
    bool thenStops = statement(yes, field(n, "consequence"), depth + 1);
    if (alternatives.isEmpty() || !result.error.isEmpty()) return false;
    auto other = alternatives.first();
    bool elseStops = type(other) == "elif_clause"
        ? decision(no, other, alternatives.mid(1), depth + 1)
        : sequence(no, children(other), depth + 1);
    return thenStops && elseStops;
}

// Lower consecutive labels into one test. Decline fallthrough and expressions
// whose repeated evaluation could change the result.
bool Importer::selection(QDomElement branch, TSNode n, int depth)
{
    bool js = result.language == "js";
    auto selector = children(field(n, js ? "value" : "condition"));
    if (selector.size() != 1 || type(selector.first()) != "identifier") {
        fail(n, tr("Use a single variable as the switch expression."));
        return false;
    }
    const auto cases = children(field(n, "body"));
    QScopedValueRollback<int> level(switchLevel, loopJumps.size());
    bool allStop = true;
    QStringList labels;
    for (int i = 0; i < cases.size(); ++i) {
        auto arm = cases[i];
        auto parts = children(arm);
        auto value = field(arm, "value");
        bool last = i == cases.size() - 1;
        if (valid(value)) {
            labels << text(selector.first()) + (js ? " === " : " == ") + text(value);
            parts.removeFirst();
            if (parts.isEmpty() && !last) continue;
        } else if (!last || !labels.isEmpty() ||
                   (type(arm) != "case_statement" && type(arm) != "switch_default")) {
            fail(arm, tr("Put default last and end each case with break or return."));
            return false;
        }
        auto path = branch;
        if (valid(value)) {
            auto test = add(branch, "if", arm);
            test.setAttribute("cond", labels.join(" || "));
            labels.clear();
            path = add(test, "branch", arm);
            branch = add(test, "branch", arm);
        }
        if (++depth > 48) { fail(arm, tr("Nesting is too deep.")); return false; }
        bool ends = !parts.isEmpty() && type(parts.last()) == "break_statement" &&
                    children(parts.last()).isEmpty();
        if (ends) parts.removeLast();
        bool stopped = sequence(path, parts, depth);
        if (!result.error.isEmpty()) return false;
        if (!stopped && !ends && !last) {
            fail(arm, tr("Put default last and end each case with break or return."));
            return false;
        }
        allStop &= stopped;
        if (!valid(value)) return allStop;
    }
    return false;
}

void Importer::returnValue(QDomElement branch, TSNode value, int depth)
{
    if (depth > 48) { fail(value, tr("Nesting is too deep.")); return; }
    if (type(value) == "conditional_expression" || type(value) == "ternary_expression") {
        auto parts = children(value);
        bool py = result.language == "py";
        auto test = py ? parts.value(1) : field(value, "condition");
        auto yes = py ? parts.value(0) : field(value, "consequence");
        auto no = py ? parts.value(2) : field(value, "alternative");
        if (valid(test) && valid(yes) && valid(no)) {
            auto choice = add(branch, "if", value);
            choice.setAttribute("cond", text(test));
            returnValue(add(choice, "branch", yes), yes, depth + 1);
            returnValue(add(choice, "branch", no), no, depth + 1);
            return;
        }
    }
    auto el = add(branch, "process", value);
    el.setAttribute("jump", "return");
    el.setAttribute("text", "return " + text(value));
}

bool Importer::statement(QDomElement branch, TSNode n, int depth)
{
    if (depth > 48) { fail(n, tr("Nesting is too deep.")); return false; }
    const auto t = type(n);
    if (t == "switch_statement") return selection(branch, n, depth);
    if (t == "block" || t == "compound_statement" || t == "statement_block") {
        auto body = children(n);
        if (t == "block" && body.isEmpty()) fail(n, tr("Expected an indented Python block."));
        return sequence(branch, body, depth);
    }
    if (t == "if_statement") {
        Nodes alternatives;
        for (auto child : children(n)) {
            if (type(child) == "else_clause" || type(child) == "elif_clause")
                alternatives.append(child);
        }
        return decision(branch, n, alternatives, depth);
    }
    if (t == "while_statement" || t == "do_statement" || t == "for_statement" ||
        t == "for_range_loop" || t == "for_in_statement") {
        if (valid(field(n, "alternative"))) {
            fail(n, tr("Loops with an else clause are not supported."));
            return false;
        }
        bool counted = t.startsWith("for");
        auto loop = add(branch, counted ? "for" : t == "do_statement" ? "post" : "pre", n);
        auto body = field(n, "body");
        if (counted) {
            QString header = slice(ts_node_start_byte(n), ts_node_start_byte(body));
            if (result.language == "py") {
                header = header.mid(header.indexOf("for") + 3).trimmed();
                if (header.endsWith(':')) header.chop(1);
            } else {
                int open = header.indexOf('(');
                header = header.mid(open + 1, header.lastIndexOf(')') - open - 1);
            }
            loop.setAttribute("header", header.trimmed());
        } else {
            loop.setAttribute("cond", condition(field(n, "condition")));
        }
        loopJumps.append(false);
        const bool stops = statement(add(loop, "branch", n), body, depth + 1);
        const bool hasJump = loopJumps.takeLast();
        return t == "do_statement" && stops && !hasJump;
    }
    if (t == "return_statement" || t == "co_return_statement" || t == "throw_statement" ||
        t == "raise_statement" || t == "break_statement" || t == "continue_statement") {
        bool local = t == "break_statement" || t == "continue_statement";
        if (t == "return_statement") {
            auto expr = children(n).value(0);
            if (type(expr) == "conditional_expression" || type(expr) == "ternary_expression") {
                returnValue(branch, expr, depth);
                return true;
            }
        }
        if (t == "break_statement" && switchLevel == loopJumps.size()) {
            fail(n, tr("Put default last and end each case with break or return."));
            return false;
        }
        if (local && (loopJumps.isEmpty() || !children(n).isEmpty())) {
            fail(n, tr("Include the surrounding loop and use an unlabelled jump."));
            return false;
        }
        if (local) loopJumps.last() = true;
        auto el = add(branch, "process", n);
        el.setAttribute("jump", local ? (t == "break_statement" ? "break" : "continue") : "return");
        QString value = text(n);
        if (value.endsWith(';')) value.chop(1);
        el.setAttribute("text", value);
        return true;
    }
    if (t == "empty_statement" || t == "preproc_include" || t == "using_declaration") return false;
    if (t == "expression_statement" || t == "declaration" || t == "lexical_declaration" ||
        t == "variable_declaration" || t == "pass_statement" || t == "assert_statement" ||
        t == "delete_statement" || t == "global_statement" || t == "nonlocal_statement" ||
        t == "import_statement" || t == "import_from_statement" || t == "yield_statement") {
        simple(branch, n);
    } else {
        fail(n, tr("Unsupported construct (%1). Select a smaller fragment.").arg(QString::fromLatin1(t)));
    }
    return false;
}

void Importer::simple(QDomElement branch, TSNode n)
{
    QString value = text(n);
    if (value.endsWith(';')) value.chop(1);
    if (value.isEmpty()) return;
    auto expr = children(n).value(0);
    static const QRegularExpression output(
        R"(^(?:(?:std::)?(?:cout|cerr|clog|wcout)\s*<<|(?:std::)?(?:printf|puts|putchar|print|println|console\.(?:log|warn|error)|alert)\s*\())");
    static const QRegularExpression input(
        R"(^(?:(?:std::)?(?:cin|wcin)\s*>>|(?:std::)?(?:scanf|getline|fgets|input|prompt)\s*\()|=\s*(?:(?:int|float|str)\s*\(\s*)?(?:input|prompt)\s*\()");
    bool out = output.match(value).hasMatch();
    if (out || input.match(value).hasMatch()) {
        auto io = add(branch, out ? "ou" : "io", n);
        io.setAttribute("vars", value);
        io.setAttribute("literal", "1");
    } else if (type(expr) == "assignment" || type(expr) == "assignment_expression") {
        auto left = field(expr, "left"), right = field(expr, "right");
        if (valid(left) && valid(right) && slice(ts_node_end_byte(left), ts_node_start_byte(right)) == "=") {
            auto assign = add(branch, "assign", n);
            assign.setAttribute("dest", text(left));
            assign.setAttribute("src", text(right));
            return;
        }
        add(branch, "process", n).setAttribute("text", value);
    } else {
        add(branch, "process", n).setAttribute("text", value);
    }
}

Result Importer::run(const QString &source, const QString &language, int selected)
{
    bytes = source.toUtf8();
    if (bytes.size() > MaxBytes || bytes.contains('\0')) {
        result.error = tr("Paste up to 256 KiB of text.");
        return result;
    }
    result.language = language.isEmpty() ? detect(source) : language;
    const TSLanguage *grammar = result.language == "cpp" ? tree_sitter_cpp() :
        result.language == "py" ? tree_sitter_python() :
        result.language == "js" ? tree_sitter_javascript() : nullptr;
    std::unique_ptr<TSParser, decltype(&ts_parser_delete)> parser(ts_parser_new(), ts_parser_delete);
    if (!grammar || !ts_parser_set_language(parser.get(), grammar)) {
        result.error = tr("Unknown source language.");
        return result;
    }
    ts_parser_set_timeout_micros(parser.get(), 350000);
    auto parseTree = [&]() {
        return Tree(ts_parser_parse_string(parser.get(), nullptr, bytes.constData(), bytes.size()), ts_tree_delete);
    };
    auto tree = parseTree();
    // C++ has ambiguous top-level expressions, e.g. cin >> n. Retry as a statement list.
    if (tree && result.language == "cpp" && ts_node_has_error(ts_tree_root_node(tree.get()))) {
        auto original = bytes;
        bytes = "void afce_fragment() {\n" + original + "\n}";
        auto wrapped = parseTree();
        if (wrapped && !ts_node_has_error(ts_tree_root_node(wrapped.get()))) {
            tree = std::move(wrapped);
            offset = 1;
        } else bytes = original;
    }
    if (!tree) {
        result.error = tr("Parsing took too long. Try a smaller fragment.");
        return result;
    }
    TSNode root = ts_tree_root_node(tree.get());
    if (ts_node_has_error(root)) {
        auto bad = firstError(root);
        fail(bad, ts_node_is_missing(bad)
             ? tr("Expected %1.").arg(QString::fromLatin1(type(bad)))
             : tr("Check the syntax and the selected language."));
        return result;
    }
    if (offset) root = field(children(root).value(0), "body");
    for (auto n : children(root)) collect(n, 0);
    if (!globals.isEmpty()) units.append({tr("Fragment"), {}, globals});
    if (units.isEmpty()) {
        result.error = tr("No executable statements found.");
        return result;
    }
    for (int i = 0; i < units.size(); ++i) {
        const auto &unit = units[i];
        if (unit.name == "main") result.selected = i;
        QString label = unit.name.isEmpty() ? tr("Function") : unit.name;
        if (units.size() > 1) label += tr("  ·  line %1").arg(line(unit.body.first()));
        result.functions << label;
    }
    if (selected >= 0 && selected < units.size()) result.selected = selected;
    auto &unit = units[result.selected];
    auto algorithm = doc.createElement("algorithm");
    algorithm.setAttribute("language", result.language);
    if (!unit.signature.isEmpty()) algorithm.setAttribute("signature", unit.signature);
    doc.appendChild(algorithm);
    auto branch = add(algorithm, "branch", unit.body.first());
    if (unit.expression) {
        returnValue(branch, unit.body.first(), 0);
    } else sequence(branch, unit.body, 0);
    if (result.error.isEmpty() && !result.blockCount) result.error = tr("No executable statements found.");
    if (result.error.isEmpty()) result.xml = doc.toString(2);
    return result;
}
} // namespace

Result parse(const QString &source, const QString &language, int selected)
{
    return Importer().run(source, language, selected);
}
} // namespace CodeImport
