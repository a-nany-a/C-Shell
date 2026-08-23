#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "lexer.h"

int space_char(char c){
    return c == ' ' || c == '\t' || c == '\n' || c == '\r';}

int special_char(char c){
    return c == '|' || c == '&' || c == '>' || c == '<' || c == ';';
}

int append_char(char *buffer, int *length, int capacity, char c){
    if (*length + 1 >= capacity) {
        return -1;
    }
    buffer[*length] = c;
    (*length)++;
    buffer[*length] = '\0';
    return 0;
}

int add_token(TokenList *tokens, TokenType type,char *value){
    Token *token = malloc(sizeof(*token));
    if (token == NULL) {
        return -1;
    }

    token->type = type;
    token->value = NULL;
    token->next = NULL;

    if (value != NULL){
        int length = strlen(value);
        token->value = malloc(length + 1);
        if (token->value == NULL) {
            free(token);
            return -1;
        }
        memcpy(token->value, value, length + 1);
    }
    if (tokens->head == NULL) {
        tokens->head = token;
        tokens->tail = token;
    }
    else {
        tokens->tail->next = token;
        tokens->tail = token;
    }
    return 0;
}

int lex_word(char *line, int *index, TokenList *tokens){
    char buffer[1025];
    int length = 0;
    buffer[0] = '\0';
    while (line[*index] != '\0' &&!space_char(line[*index]) &&!special_char(line[*index])) {
        char c = line[*index];
        if (c == '\\') {
            (*index)++;
            if (line[*index] == '\0') {return -1;}

            if (append_char(buffer, &length, sizeof(buffer),line[*index]) == -1) {
                return -1;
            }
            (*index)++;
            continue;
        }

        if (c == '"') {
            (*index)++; 
            while (line[*index] != '\0' && line[*index] != '"') {
                if (line[*index] == '\\') {
                    (*index)++;
                    if (line[*index] == '\0') {
                        return -1;
                    }

                    if (line[*index] == '"' ||line[*index] == '\\') {
                        if (append_char(buffer, &length, sizeof(buffer),line[*index]) == -1) {
                            return -1;}
                    }
                    else {
                        if (append_char(buffer, &length,sizeof(buffer), '\\') == -1) {
                            return -1;
                        }

                        if (append_char(buffer, &length,sizeof(buffer),line[*index]) == -1) {
                            return -1;
                        }
                    }
                    (*index)++;
                }
                else {
                    if (append_char(buffer, &length,sizeof(buffer),line[*index]) == -1) {
                        return -1;
                    }
                    (*index)++;
                }
            }
            if (line[*index] != '"') {
                return -1;
            }
            (*index)++;
            continue;
        }

        if (c == '\'') {
            (*index)++;
            while (line[*index] != '\0' && line[*index] != '\'') {
                if (append_char(buffer, &length,sizeof(buffer),line[*index]) == -1) {
                    return -1;}
                (*index)++;
            }

            if (line[*index] != '\'') return -1;
            (*index)++;
            continue;
        }

        if (append_char(buffer, &length,sizeof(buffer), c) == -1) { //Ordinary character
            return -1;
        }

        (*index)++;
    }

    return add_token(tokens, TOKEN_WORD, buffer);
}

int lex_line(char *line, TokenList *tokens)
{
   int index = 0;
    tokens->head = NULL;
    tokens->tail = NULL;

    while (line[index] != '\0') {
        if (space_char(line[index])) {//space is discarded
            index++;
            continue;
        }

        if (line[index] == '|') { //operators
            if (add_token(tokens, TOKEN_PIPE, NULL) == -1) {
                free_tokens(tokens);
                return -1;
            }
            index++;
            continue;
        }

        if (line[index] == '&') {
            if (add_token(tokens, TOKEN_AMP, NULL) == -1) {
                free_tokens(tokens);
                return -1;
            }
            index++;
            continue;
        }

        if (line[index] == ';') {
            if (add_token(tokens, TOKEN_SEMI, NULL) == -1) {
                free_tokens(tokens);
                return -1;
            }
            index++;
            continue;
        }

        if (line[index] == '<') {
            if (add_token(tokens, TOKEN_LT, NULL) == -1) {
                free_tokens(tokens);
                return -1;
            }
            index++;
            continue;
        }

        if (line[index] == '>') {
            if (line[index + 1] == '>') {
                if (add_token(tokens, TOKEN_GTGT, NULL) == -1) {
                    free_tokens(tokens);
                    return -1;
                }
                index += 2;
            }
            else {
                if (add_token(tokens, TOKEN_GT, NULL) == -1) {
                    free_tokens(tokens);
                    return -1;
                }
                index++;
            }

            continue;
        }
        if (lex_word(line, &index, tokens) == -1) {
            free_tokens(tokens);
            return -1;
        }
    }

    return 0;
}

void free_tokens(TokenList *tokens){
    Token *current = tokens->head;
    while (current != NULL) {
        Token *next = current->next;
        free(current->value);
        free(current);
        current = next;
    }

    tokens->head = NULL;
    tokens->tail = NULL;
}