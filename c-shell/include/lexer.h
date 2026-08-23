#ifndef LEXER_H
#define LEXER_H
#include <stddef.h>

typedef enum{
    TOKEN_WORD,
    TOKEN_PIPE,
    TOKEN_AMP,
    TOKEN_SEMI,
    TOKEN_LT,
    TOKEN_GT,
    TOKEN_GTGT
} TokenType;

typedef struct Token {
    TokenType type;
    char *value;
    struct Token *next;
} Token;

typedef struct {
    Token *head;
    Token *tail;
} TokenList;

int lex_line(char *line, TokenList *tokens); // 0 passed; -1 lex error

void free_tokens(TokenList *tokens);

#endif