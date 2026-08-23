#include "parser.h"

int is_type(Token *token, TokenType type)
{ return token != NULL && token->type == type;}

int p_arg(Token **current);
int p_cmd(Token **current);
int p_tgt(Token **current);
int p_bg(Token **current);

int parse_line_internal(Token **current)
{
    if (*current == NULL) { return 1;}

    if (is_type(*current, TOKEN_WORD)==0) {
        return 0;}

    *current = (*current)->next;
    return p_arg(current);
}

int p_arg(Token **current)
{ 
    if (*current == NULL) {
        return 1;}

    if (is_type(*current, TOKEN_WORD)) {
        *current = (*current)->next;
        return p_arg(current);
    }

    if (is_type(*current, TOKEN_LT)) {
        *current = (*current)->next;
        return p_tgt(current);}

    if (is_type(*current, TOKEN_GT)) {
        *current = (*current)->next;
        return p_tgt(current); }

    if (is_type(*current, TOKEN_GTGT)) {
        *current = (*current)->next;
        return p_tgt(current);
    }

    if (is_type(*current, TOKEN_PIPE)) {
        *current = (*current)->next;
        return p_cmd(current);
    }

    if (is_type(*current, TOKEN_SEMI)) {
       *current = (*current)->next;
        return p_cmd(current);
    }

    if (is_type(*current, TOKEN_AMP)) {
        *current = (*current)->next;
        return p_bg(current);
    }

    return 0;
}

int p_cmd(Token **current)
{
    if (!is_type(*current, TOKEN_WORD)) {
        return 0;}
    *current = (*current)->next;
    return p_arg(current);
}

int p_tgt(Token **current)
{
    if (!is_type(*current, TOKEN_WORD)) {
        return 0;}
    *current = (*current)->next;
    return p_arg(current);
}

int p_bg(Token **current)
{
    if (*current == NULL) {
        return 1;}

    if (is_type(*current, TOKEN_WORD)) {
        *current = (*current)->next;
        return p_arg(current);
    }
    return 0;
}

int parse_line( TokenList *tokens)
{
    Token *current = tokens->head;
    return parse_line_internal(&current) && current == NULL;
}
