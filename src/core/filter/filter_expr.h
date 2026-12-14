// SPDX-License-Identifier: MIT
#pragma once

#include "packet/packet.h"

#include <QString>
#include <memory>
#include <optional>
#include <variant>
#include <vector>

namespace wh::filter {

// ---- AST --------------------------------------------------------------
// Composite (Ezust 8.2): And/Or hold child expressions, leaves are Match/Text.
// Operations over the tree are visitors (std::visit), so adding an operation
// (evaluate, print, ...) never touches the node types.

enum class Field { SrcIp, DstIp, AnyIp, SrcPort, DstPort, AnyPort, Protocol, SrcMac, DstMac, AnyMac, Length, Info };
enum class Op    { Eq, Ne, Contains, Lt, Le, Gt, Ge };

struct Node;
using NodePtr = std::shared_ptr<const Node>;

struct Match { Field field; Op op; QString value; };  // ip.src == 10.0.0.1
struct Text  { QString needle; };                     // free text: substring anywhere
struct Not   { NodePtr child; };
struct And   { std::vector<NodePtr> children; };
struct Or    { std::vector<NodePtr> children; };

struct Node { std::variant<Match, Text, Not, And, Or> v; };

// ---- Public API -------------------------------------------------------
class Expression
{
public:
    Expression() = default;                    // empty = matches everything
    explicit Expression(NodePtr root) : m_root(std::move(root)) {}

    bool isEmpty() const { return !m_root; }
    bool matches(const Packet &p) const;
    QString toString() const;                  // canonical form, for tests / tooltips

private:
    NodePtr m_root;
};

struct ParseError
{
    QString message;
    int     position = 0;                      // character offset in the input
};

struct ParseResult
{
    std::optional<Expression> expression;
    std::optional<ParseError> error;
    explicit operator bool() const { return expression.has_value(); }
};

// Grammar (case-insensitive):
//   expr    := orExpr
//   orExpr  := andExpr ( ("or" | "||") andExpr )*
//   andExpr := unary ( ("and" | "&&")? unary )*      -- juxtaposition means AND
//   unary   := ("not" | "!") unary | primary
//   primary := "(" expr ")" | field op value | "port" N | "host" X | word
//   field   := ip.src ip.dst ip ip.addr port tcp.port udp.port srcport dstport
//              tcp.srcport tcp.dstport udp.srcport udp.dstport proto protocol
//              eth.src eth.dst eth.addr mac.src mac.dst len frame.len info
//   op      := == != contains > >= < <=
//   word    := tcp | udp | icmp | ... (protocol), a number (port), or free text
ParseResult parse(const QString &input);

} // namespace wh::filter
