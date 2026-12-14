// SPDX-License-Identifier: MIT
#pragma once

#include "packet/packet.h"

#include <QString>
#include <memory>
#include <optional>
#include <variant>
#include <vector>

namespace wh::filter {

enum class Field { SrcIp, DstIp, AnyIp, SrcPort, DstPort, AnyPort, Protocol, SrcMac, DstMac, AnyMac, Length, Info };
enum class Op    { Eq, Ne, Contains, Lt, Le, Gt, Ge };

struct Node;
using NodePtr = std::shared_ptr<const Node>;

struct Match { Field field; Op op; QString value; };
struct Text  { QString needle; };
struct Not   { NodePtr child; };
struct And   { std::vector<NodePtr> children; };
struct Or    { std::vector<NodePtr> children; };

struct Node { std::variant<Match, Text, Not, And, Or> v; };

class Expression
{
public:
    Expression() = default;
    explicit Expression(NodePtr root) : m_root(std::move(root)) {}

    bool isEmpty() const { return !m_root; }
    bool matches(const Packet &p) const;
    QString toString() const;

private:
    NodePtr m_root;
};

struct ParseError
{
    QString message;
    int     position = 0;
};

struct ParseResult
{
    std::optional<Expression> expression;
    std::optional<ParseError> error;
    explicit operator bool() const { return expression.has_value(); }
};

ParseResult parse(const QString &input);

}
