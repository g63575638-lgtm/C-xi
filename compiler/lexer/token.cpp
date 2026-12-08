#include "compiler/lexer/token.h"

namespace cxi {

const char* tokenTypeName(Tok t) {
    switch (t) {
        case Tok::End: return "end of file";
        case Tok::Ident: return "identifier";
        case Tok::IntLit: return "integer literal";
        case Tok::FloatLit: return "float literal";
        case Tok::StrLit: return "string literal";
        case Tok::CharLit: return "character literal";
        case Tok::KwFn: return "'fn'";
        case Tok::KwLet: return "'let'";
        case Tok::KwConst: return "'const'";
        case Tok::KwUsing: return "'using'";
        case Tok::KwIf: return "'if'";
        case Tok::KwElse: return "'else'";
        case Tok::KwWhile: return "'while'";
        case Tok::KwFor: return "'for'";
        case Tok::KwEach: return "'each'";
        case Tok::KwRepeat: return "'repeat'";
        case Tok::KwReturn: return "'return'";
        case Tok::KwStop: return "'stop'";
        case Tok::KwSkip: return "'skip'";
        case Tok::KwMatch: return "'match'";
        case Tok::KwGuard: return "'guard'";
        case Tok::KwAttempt: return "'attempt'";
        case Tok::KwCatch: return "'catch'";
        case Tok::KwDefer: return "'defer'";
        case Tok::KwRecord: return "'record'";
        case Tok::KwEnum: return "'enum'";
        case Tok::KwInterface: return "'interface'";
        case Tok::KwGeneric: return "'generic'";
        case Tok::KwScope: return "'scope'";
        case Tok::KwAsync: return "'async'";
        case Tok::KwAwait: return "'await'";
        case Tok::KwThread: return "'thread'";
        case Tok::KwLambda: return "'lambda'";
        case Tok::KwTrue: return "'true'";
        case Tok::KwFalse: return "'false'";
        case Tok::KwShow: return "'show'";
        case Tok::KwIn: return "'in'";
        case Tok::KwAs: return "'as'";
        case Tok::KwNative: return "'native'";
        case Tok::LParen: return "'('";
        case Tok::RParen: return "')'";
        case Tok::LBrace: return "'{'";
        case Tok::RBrace: return "'}'";
        case Tok::LBracket: return "'['";
        case Tok::RBracket: return "']'";
        case Tok::Comma: return "','";
        case Tok::Semi: return "';'";
        case Tok::Colon: return "':'";
        case Tok::Arrow: return "'->'";
        case Tok::Dot: return "'.'";
        case Tok::Question: return "'?'";
        case Tok::Assign: return "'='";
        case Tok::Plus: return "'+'";
        case Tok::Minus: return "'-'";
        case Tok::Star: return "'*'";
        case Tok::Slash: return "'/'";
        case Tok::Percent: return "'%'";
        case Tok::PlusAssign: return "'+='";
        case Tok::MinusAssign: return "'-='";
        case Tok::StarAssign: return "'*='";
        case Tok::SlashAssign: return "'/='";
        case Tok::PercentAssign: return "'%='";
        case Tok::EqEq: return "'=='";
        case Tok::NotEq: return "'!='";
        case Tok::Lt: return "'<'";
        case Tok::Le: return "'<='";
        case Tok::Gt: return "'>'";
        case Tok::Ge: return "'>='";
        case Tok::AndAnd: return "'&&'";
        case Tok::OrOr: return "'||'";
        case Tok::Not: return "'!'";
        case Tok::Amp: return "'&'";
        case Tok::Pipe: return "'|'";
        case Tok::Caret: return "'^'";
        case Tok::Tilde: return "'~'";
        case Tok::Shl: return "'<<'";
        case Tok::Shr: return "'>>'";
        case Tok::Hash: return "'#'";
        case Tok::At: return "'@'";
    }
    return "token";
}

const char* tokenSpelling(Tok t) { return tokenTypeName(t); }

} // namespace cxi
