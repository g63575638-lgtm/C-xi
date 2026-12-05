#pragma once

#include <cstdint>
#include <string>

#include "compiler/support/source.h"

namespace cxi {

enum class Tok : uint8_t {
    End,
    Ident,
    IntLit,
    FloatLit,
    StrLit,
    CharLit,

    // Keywords
    KwFn,
    KwLet,
    KwConst,
    KwUsing,
    KwIf,
    KwElse,
    KwWhile,
    KwFor,
    KwEach,
    KwRepeat,
    KwReturn,
    KwStop,
    KwSkip,
    KwMatch,
    KwGuard,
    KwAttempt,
    KwCatch,
    KwDefer,
    KwRecord,
    KwEnum,
    KwInterface,
    KwGeneric,
    KwScope,
    KwAsync,
    KwAwait,
    KwThread,
    KwLambda,
    KwTrue,
    KwFalse,
    KwShow,
    KwIn,
    KwAs,
    KwNative,

    // Punctuation
    LParen,
    RParen,
    LBrace,
    RBrace,
    LBracket,
    RBracket,
    Comma,
    Semi,
    Colon,
    Arrow,
    Dot,
    Question,
    Assign,
    Plus,
    Minus,
    Star,
    Slash,
    Percent,
    PlusAssign,
    MinusAssign,
    StarAssign,
    SlashAssign,
    PercentAssign,
    EqEq,
    NotEq,
    Lt,
    Le,
    Gt,
    Ge,
    AndAnd,
    OrOr,
    Not,
    Amp,
    Pipe,
    Caret,
    Tilde,
    Shl,
    Shr,
    Hash,
    At,
};

struct Token {
    Tok type = Tok::End;
    SourceLoc loc;
    std::string text;     // identifier name, string value (decoded), etc.
    int64_t intVal = 0;
    double floatVal = 0.0;
    uint32_t charVal = 0;

    bool is(Tok t) const { return type == t; }
};

const char* tokenTypeName(Tok t);

// Human readable spelling, used in "expected X" diagnostics.
const char* tokenSpelling(Tok t);

} // namespace cxi
