// SPDX-License-Identifier: MIT
#include "filter_expr.h"

#include <QHash>
#include <QSet>

namespace wh::filter {
namespace {

template <class... Ts> struct overloaded : Ts... { using Ts::operator()...; };
template <class... Ts> overloaded(Ts...) -> overloaded<Ts...>;

// ---- Tokenizer --------------------------------------------------------
enum class Tok { Word, Op, LParen, RParen, End };

struct Token
{
    Tok     kind;
    QString text;
    int     pos;
};

std::vector<Token> tokenize(const QString &s, std::optional<ParseError> &err)
{
    std::vector<Token> out;
    int i = 0;
    const int n = int(s.size());
    while (i < n) {
        const QChar c = s[i];
        if (c.isSpace()) { ++i; continue; }
        if (c == QLatin1Char('(')) { out.push_back({Tok::LParen, QStringLiteral("("), i++}); continue; }
        if (c == QLatin1Char(')')) { out.push_back({Tok::RParen, QStringLiteral(")"), i++}); continue; }

        // two-char operators first
        const QString two = s.mid(i, 2);
        if (two == u"==" || two == u"!=" || two == u">=" || two == u"<=" || two == u"&&" || two == u"||") {
            out.push_back({Tok::Op, two, i});
            i += 2;
            continue;
        }
        if (c == QLatin1Char('>') || c == QLatin1Char('<') || c == QLatin1Char('!')) {
            out.push_back({Tok::Op, QString(c), i++});
            continue;
        }
        if (c == QLatin1Char('"')) {                         // quoted text
            const int start = i++;
            QString text;
            while (i < n && s[i] != QLatin1Char('"')) text += s[i++];
            if (i >= n) { err = ParseError{QStringLiteral("Unterminated quote"), start}; return {}; }
            ++i;
            out.push_back({Tok::Word, text, start});
            continue;
        }
        const int start = i;
        while (i < n && !s[i].isSpace() && s[i] != QLatin1Char('(') && s[i] != QLatin1Char(')')
               && s[i] != QLatin1Char('=') && s[i] != QLatin1Char('<') && s[i] != QLatin1Char('>')
               && !(s[i] == QLatin1Char('!') && i + 1 < n && s[i + 1] == QLatin1Char('=')))
            ++i;
        out.push_back({Tok::Word, s.mid(start, i - start), start});
    }
    out.push_back({Tok::End, {}, n});
    return out;
}

const QHash<QString, Field> &fieldTable()
{
    static const QHash<QString, Field> t{
        {QStringLiteral("ip.src"), Field::SrcIp},       {QStringLiteral("src"), Field::SrcIp},
        {QStringLiteral("ip.dst"), Field::DstIp},       {QStringLiteral("dst"), Field::DstIp},
        {QStringLiteral("ip"), Field::AnyIp},           {QStringLiteral("ip.addr"), Field::AnyIp},
        {QStringLiteral("host"), Field::AnyIp},
        {QStringLiteral("port"), Field::AnyPort},       {QStringLiteral("tcp.port"), Field::AnyPort},
        {QStringLiteral("udp.port"), Field::AnyPort},
        {QStringLiteral("srcport"), Field::SrcPort},    {QStringLiteral("tcp.srcport"), Field::SrcPort},
        {QStringLiteral("udp.srcport"), Field::SrcPort},
        {QStringLiteral("dstport"), Field::DstPort},    {QStringLiteral("tcp.dstport"), Field::DstPort},
        {QStringLiteral("udp.dstport"), Field::DstPort},
        {QStringLiteral("proto"), Field::Protocol},     {QStringLiteral("protocol"), Field::Protocol},
        {QStringLiteral("eth.src"), Field::SrcMac},     {QStringLiteral("mac.src"), Field::SrcMac},
        {QStringLiteral("eth.dst"), Field::DstMac},     {QStringLiteral("mac.dst"), Field::DstMac},
        {QStringLiteral("eth.addr"), Field::AnyMac},    {QStringLiteral("mac"), Field::AnyMac},
        {QStringLiteral("len"), Field::Length},         {QStringLiteral("frame.len"), Field::Length},
        {QStringLiteral("info"), Field::Info},
    };
    return t;
}

const QSet<QString> &protocolWords()
{
    static const QSet<QString> p{
        QStringLiteral("tcp"),  QStringLiteral("udp"),   QStringLiteral("icmp"), QStringLiteral("icmpv6"),
        QStringLiteral("arp"),  QStringLiteral("dns"),   QStringLiteral("mdns"), QStringLiteral("quic"),
        QStringLiteral("igmp"), QStringLiteral("gre"),   QStringLiteral("esp"),  QStringLiteral("sctp"),
    };
    return p;
}

std::optional<Op> toOp(const QString &t)
{
    if (t == u"==") return Op::Eq;
    if (t == u"!=") return Op::Ne;
    if (t == u">")  return Op::Gt;
    if (t == u">=") return Op::Ge;
    if (t == u"<")  return Op::Lt;
    if (t == u"<=") return Op::Le;
    if (t.compare(u"contains", Qt::CaseInsensitive) == 0) return Op::Contains;
    return std::nullopt;
}

bool isNumericField(Field f)
{
    return f == Field::SrcPort || f == Field::DstPort || f == Field::AnyPort || f == Field::Length;
}

NodePtr make(auto node) { return std::make_shared<const Node>(Node{std::move(node)}); }

// ---- Recursive-descent parser -----------------------------------------
class Parser
{
public:
    explicit Parser(std::vector<Token> toks) : m_toks(std::move(toks)) {}

    NodePtr parseAll()
    {
        NodePtr n = parseOr();
        if (!m_err && peek().kind != Tok::End)
            fail(QStringLiteral("Unexpected '%1'").arg(peek().text), peek().pos);
        return m_err ? nullptr : n;
    }
    std::optional<ParseError> error() const { return m_err; }

private:
    const Token &peek() const { return m_toks[m_i]; }
    Token next() { return m_toks[m_i < m_toks.size() - 1 ? m_i++ : m_i]; }
    bool isWord(const char *w) const
    {
        return peek().kind == Tok::Word && peek().text.compare(QLatin1String(w), Qt::CaseInsensitive) == 0;
    }
    NodePtr fail(const QString &msg, int pos)
    {
        if (!m_err) m_err = ParseError{msg, pos};
        return nullptr;
    }

    NodePtr parseOr()
    {
        std::vector<NodePtr> parts{parseAnd()};
        while (!m_err && (isWord("or") || (peek().kind == Tok::Op && peek().text == u"||"))) {
            next();
            parts.push_back(parseAnd());
        }
        if (m_err) return nullptr;
        return parts.size() == 1 ? parts.front() : make(Or{std::move(parts)});
    }

    NodePtr parseAnd()
    {
        std::vector<NodePtr> parts{parseUnary()};
        while (!m_err) {
            if (isWord("and") || (peek().kind == Tok::Op && peek().text == u"&&")) { next(); }
            else if (peek().kind == Tok::End || peek().kind == Tok::RParen || isWord("or")
                     || (peek().kind == Tok::Op && peek().text == u"||")) { break; }
            parts.push_back(parseUnary());                   // juxtaposition = AND
        }
        if (m_err) return nullptr;
        return parts.size() == 1 ? parts.front() : make(And{std::move(parts)});
    }

    NodePtr parseUnary()
    {
        if (isWord("not") || (peek().kind == Tok::Op && peek().text == u"!")) {
            next();
            NodePtr child = parseUnary();
            return child ? make(Not{child}) : nullptr;
        }
        return parsePrimary();
    }

    NodePtr parsePrimary()
    {
        const Token t = peek();
        if (t.kind == Tok::LParen) {
            next();
            NodePtr inner = parseOr();
            if (m_err) return nullptr;
            if (peek().kind != Tok::RParen) return fail(QStringLiteral("Missing ')'"), peek().pos);
            next();
            return inner;
        }
        if (t.kind != Tok::Word) return fail(QStringLiteral("Expected a term"), t.pos);
        next();

        const QString word = t.text.toLower();
        const auto field = fieldTable().find(word);

        if (field != fieldTable().end()) {
            // "field op value"
            const Token opTok = peek();
            std::optional<Op> op;
            if (opTok.kind == Tok::Op || (opTok.kind == Tok::Word && toOp(opTok.text))) op = toOp(opTok.text);
            if (op) {
                next();
                const Token val = next();
                if (val.kind != Tok::Word) return fail(QStringLiteral("Expected a value after '%1'").arg(opTok.text), val.pos);
                return makeMatch(*field, *op, val);
            }
            // BPF-style shorthand: "port 443", "host 10.0.0.1"
            if ((*field == Field::AnyPort || *field == Field::AnyIp) && peek().kind == Tok::Word
                && !isWord("and") && !isWord("or"))
                return makeMatch(*field, Op::Eq, next());
            if (*field == Field::AnyPort || *field == Field::AnyIp || *field == Field::SrcIp || *field == Field::DstIp)
                return fail(QStringLiteral("'%1' needs an operator and a value").arg(t.text), opTok.pos);
        }

        if (protocolWords().contains(word))
            return make(Match{Field::Protocol, Op::Eq, word});

        bool isNum = false;
        const uint n = word.toUInt(&isNum);
        if (isNum && n <= 65535)
            return make(Match{Field::AnyPort, Op::Eq, word});

        return make(Text{word});
    }

    NodePtr makeMatch(Field f, Op op, const Token &val)
    {
        if (isNumericField(f)) {
            bool ok = false;
            val.text.toUInt(&ok);
            if (!ok) return fail(QStringLiteral("'%1' is not a number").arg(val.text), val.pos);
        } else if (op != Op::Eq && op != Op::Ne && op != Op::Contains) {
            return fail(QStringLiteral("Comparison needs a numeric field"), val.pos);
        }
        return make(Match{f, op, val.text.toLower()});
    }

    std::vector<Token>        m_toks;
    std::size_t               m_i = 0;
    std::optional<ParseError> m_err;
};

// ---- Evaluation visitor -----------------------------------------------
bool compareText(const QString &actual, Op op, const QString &value)
{
    switch (op) {
    case Op::Eq:       return actual.compare(value, Qt::CaseInsensitive) == 0;
    case Op::Ne:       return actual.compare(value, Qt::CaseInsensitive) != 0;
    case Op::Contains: return actual.contains(value, Qt::CaseInsensitive);
    default:           return false;
    }
}

bool compareNum(quint32 actual, Op op, quint32 value)
{
    switch (op) {
    case Op::Eq: return actual == value;
    case Op::Ne: return actual != value;
    case Op::Lt: return actual <  value;
    case Op::Le: return actual <= value;
    case Op::Gt: return actual >  value;
    case Op::Ge: return actual >= value;
    case Op::Contains: return QString::number(actual).contains(QString::number(value));
    }
    return false;
}

bool evalMatch(const Match &m, const PacketFields &p)
{
    const quint32 num = m.value.toUInt();
    // For "any" fields, != means "neither side equals" (Wireshark semantics).
    auto either = [&](auto a, auto b, auto cmp) {
        return m.op == Op::Ne ? (cmp(a, Op::Ne) && cmp(b, Op::Ne)) : (cmp(a, m.op) || cmp(b, m.op));
    };
    auto txt = [&](const QString &s, Op op) { return compareText(s, op, m.value); };
    auto nmb = [&](quint32 v, Op op) { return compareNum(v, op, num); };

    switch (m.field) {
    case Field::SrcIp:    return txt(p.srcIp, m.op);
    case Field::DstIp:    return txt(p.dstIp, m.op);
    case Field::AnyIp:    return either(p.srcIp, p.dstIp, txt);
    case Field::SrcMac:   return txt(p.srcMac, m.op);
    case Field::DstMac:   return txt(p.dstMac, m.op);
    case Field::AnyMac:   return either(p.srcMac, p.dstMac, txt);
    case Field::Protocol: return txt(p.protocol, m.op)
                                 || (m.op == Op::Eq && m.value == u"udp" && (p.ipProto == 17))
                                 || (m.op == Op::Eq && m.value == u"tcp" && (p.ipProto == 6));
    case Field::Info:     return txt(p.info, m.op);
    case Field::SrcPort:  return (p.srcPort || p.dstPort) && nmb(p.srcPort, m.op);
    case Field::DstPort:  return (p.srcPort || p.dstPort) && nmb(p.dstPort, m.op);
    case Field::AnyPort:  return (p.srcPort || p.dstPort) && either(quint32(p.srcPort), quint32(p.dstPort), nmb);
    case Field::Length:   return nmb(p.length, m.op);
    }
    return false;
}

bool eval(const NodePtr &n, const PacketFields &p)
{
    return std::visit(overloaded{
        [&](const Match &m) { return evalMatch(m, p); },
        [&](const Text &t) {
            for (const QString *s : {&p.srcIp, &p.dstIp, &p.protocol, &p.info, &p.srcMac, &p.dstMac})
                if (s->contains(t.needle, Qt::CaseInsensitive)) return true;
            return false;
        },
        [&](const Not &x) { return !eval(x.child, p); },
        [&](const And &x) { return std::all_of(x.children.begin(), x.children.end(),
                                               [&](const NodePtr &c) { return eval(c, p); }); },
        [&](const Or &x)  { return std::any_of(x.children.begin(), x.children.end(),
                                               [&](const NodePtr &c) { return eval(c, p); }); },
    }, n->v);
}

// ---- Printing visitor -------------------------------------------------
QString fieldName(Field f)
{
    switch (f) {
    case Field::SrcIp: return QStringLiteral("ip.src");    case Field::DstIp: return QStringLiteral("ip.dst");
    case Field::AnyIp: return QStringLiteral("ip.addr");   case Field::SrcPort: return QStringLiteral("srcport");
    case Field::DstPort: return QStringLiteral("dstport"); case Field::AnyPort: return QStringLiteral("port");
    case Field::Protocol: return QStringLiteral("proto");  case Field::SrcMac: return QStringLiteral("eth.src");
    case Field::DstMac: return QStringLiteral("eth.dst");  case Field::AnyMac: return QStringLiteral("eth.addr");
    case Field::Length: return QStringLiteral("len");      case Field::Info: return QStringLiteral("info");
    }
    return {};
}

QString opName(Op o)
{
    switch (o) {
    case Op::Eq: return QStringLiteral("==");  case Op::Ne: return QStringLiteral("!=");
    case Op::Lt: return QStringLiteral("<");   case Op::Le: return QStringLiteral("<=");
    case Op::Gt: return QStringLiteral(">");   case Op::Ge: return QStringLiteral(">=");
    case Op::Contains: return QStringLiteral("contains");
    }
    return {};
}

QString print(const NodePtr &n)
{
    auto join = [](const std::vector<NodePtr> &c, const QString &sep) -> QString {
        QStringList parts;
        for (const NodePtr &x : c) parts << print(x);
        return QStringLiteral("(") + parts.join(sep) + QStringLiteral(")");
    };
    return std::visit(overloaded{
        [](const Match &m) -> QString { return QStringLiteral("%1 %2 %3").arg(fieldName(m.field), opName(m.op), m.value); },
        [](const Text &t) -> QString { return QStringLiteral("\"%1\"").arg(t.needle); },
        [](const Not &x) -> QString  { return QStringLiteral("not ") + print(x.child); },
        [&](const And &x) -> QString { return join(x.children, QStringLiteral(" and ")); },
        [&](const Or &x) -> QString  { return join(x.children, QStringLiteral(" or ")); },
    }, n->v);
}

} // namespace

bool Expression::matches(const Packet &p) const
{
    return !m_root || eval(m_root, p.fields());
}

QString Expression::toString() const
{
    return m_root ? print(m_root) : QString();
}

ParseResult parse(const QString &input)
{
    ParseResult r;
    if (input.trimmed().isEmpty()) {
        r.expression = Expression{};
        return r;
    }
    std::optional<ParseError> err;
    auto toks = tokenize(input, err);
    if (err) { r.error = err; return r; }

    Parser p(std::move(toks));
    NodePtr root = p.parseAll();
    if (p.error()) { r.error = p.error(); return r; }
    r.expression = Expression(root);
    return r;
}

} // namespace wh::filter
