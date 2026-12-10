#include <ctype.h>
#include <limits.h>
#include <process.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef enum {
    TOKEN_EOF,
    TOKEN_INVALID,
    TOKEN_IDENTIFIER,
    TOKEN_NUMBER,
    TOKEN_INT,
    TOKEN_MAIN,
    TOKEN_PRINT,
    TOKEN_RETURN,
    TOKEN_LPAREN,
    TOKEN_RPAREN,
    TOKEN_LBRACE,
    TOKEN_RBRACE,
    TOKEN_SEMICOLON,
    TOKEN_ASSIGN,
    TOKEN_PLUS,
    TOKEN_MINUS,
    TOKEN_STAR,
    TOKEN_SLASH,
    TOKEN_PERCENT
} TokenKind;

typedef struct {
    TokenKind kind;
    const char *start;
    size_t length;
    int line;
    int column;
    const char *error_message;
} Token;

typedef struct {
    const char *source;
    size_t position;
    int line;
    int column;
} Lexer;

typedef struct {
    const char *name;
    size_t length;
} Variable;

typedef struct {
    Lexer lexer;
    Token token;
    FILE *output;
    Variable variables[128];
    size_t variable_count;
    int has_return;
    int failed;
} Parser;

static char lexer_take(Lexer *lexer)
{
    char ch = lexer->source[lexer->position++];

    if (ch == '\n') {
        lexer->line++;
        lexer->column = 1;
    } else {
        lexer->column++;
    }
    return ch;
}

static int token_is_word(Token token, const char *word)
{
    size_t length = strlen(word);
    return token.length == length && memcmp(token.start, word, length) == 0;
}

static Token lexer_next(Lexer *lexer)
{
    Token token = {0};

    for (;;) {
        while (isspace((unsigned char)lexer->source[lexer->position])) {
            lexer_take(lexer);
        }

        if (lexer->source[lexer->position] == '/' &&
            lexer->source[lexer->position + 1] == '/') {
            while (lexer->source[lexer->position] != '\0' &&
                   lexer->source[lexer->position] != '\n') {
                lexer_take(lexer);
            }
            continue;
        }

        if (lexer->source[lexer->position] == '/' &&
            lexer->source[lexer->position + 1] == '*') {
            int comment_line = lexer->line;
            int comment_column = lexer->column;
            lexer_take(lexer);
            lexer_take(lexer);
            while (lexer->source[lexer->position] != '\0' &&
                   !(lexer->source[lexer->position] == '*' &&
                     lexer->source[lexer->position + 1] == '/')) {
                lexer_take(lexer);
            }
            if (lexer->source[lexer->position] == '\0') {
                token.kind = TOKEN_INVALID;
                token.line = comment_line;
                token.column = comment_column;
                token.error_message = "unterminated block comment";
                return token;
            }
            lexer_take(lexer);
            lexer_take(lexer);
            continue;
        }
        break;
    }

    token.start = lexer->source + lexer->position;
    token.line = lexer->line;
    token.column = lexer->column;

    {
        unsigned char ch = (unsigned char)lexer->source[lexer->position];
        if (ch == '\0') {
            token.kind = TOKEN_EOF;
            return token;
        }

        if (isalpha(ch) || ch == '_') {
            lexer_take(lexer);
            while (isalnum((unsigned char)lexer->source[lexer->position]) ||
                   lexer->source[lexer->position] == '_') {
                lexer_take(lexer);
            }
            token.length = (size_t)((lexer->source + lexer->position) -
                                    token.start);
            token.kind = TOKEN_IDENTIFIER;
            if (token_is_word(token, "int")) {
                token.kind = TOKEN_INT;
            } else if (token_is_word(token, "main")) {
                token.kind = TOKEN_MAIN;
            } else if (token_is_word(token, "print")) {
                token.kind = TOKEN_PRINT;
            } else if (token_is_word(token, "return")) {
                token.kind = TOKEN_RETURN;
            }
            return token;
        }

        if (isdigit(ch)) {
            unsigned long value = 0;
            int out_of_range = 0;

            while (isdigit((unsigned char)lexer->source[lexer->position])) {
                unsigned int digit =
                    (unsigned int)(lexer->source[lexer->position] - '0');
                if (value > ((unsigned long)INT_MAX - digit) / 10) {
                    out_of_range = 1;
                } else if (!out_of_range) {
                    value = value * 10 + digit;
                }
                lexer_take(lexer);
            }
            token.length = (size_t)((lexer->source + lexer->position) -
                                    token.start);
            token.kind = out_of_range ? TOKEN_INVALID : TOKEN_NUMBER;
            if (out_of_range) {
                token.error_message = "integer literal is too large";
            }
            return token;
        }

        lexer_take(lexer);
        token.length = 1;
        switch (ch) {
        case '(':
            token.kind = TOKEN_LPAREN;
            break;
        case ')':
            token.kind = TOKEN_RPAREN;
            break;
        case '{':
            token.kind = TOKEN_LBRACE;
            break;
        case '}':
            token.kind = TOKEN_RBRACE;
            break;
        case ';':
            token.kind = TOKEN_SEMICOLON;
            break;
        case '=':
            token.kind = TOKEN_ASSIGN;
            break;
        case '+':
            token.kind = TOKEN_PLUS;
            break;
        case '-':
            token.kind = TOKEN_MINUS;
            break;
        case '*':
            token.kind = TOKEN_STAR;
            break;
        case '/':
            token.kind = TOKEN_SLASH;
            break;
        case '%':
            token.kind = TOKEN_PERCENT;
            break;
        default:
            token.kind = TOKEN_INVALID;
            token.error_message = "unexpected character";
            break;
        }
    }
    return token;
}

static void parser_error(Parser *parser, const char *message)
{
    if (!parser->failed) {
        fprintf(stderr, "compiler: %d:%d: %s\n",
                parser->token.line, parser->token.column, message);
        parser->failed = 1;
    }
}

static void parser_advance(Parser *parser)
{
    parser->token = lexer_next(&parser->lexer);
    if (parser->token.kind == TOKEN_INVALID) {
        parser_error(parser, parser->token.error_message);
    }
}

static int parser_expect(Parser *parser, TokenKind kind, const char *expected)
{
    if (parser->failed) {
        return 0;
    }
    if (parser->token.kind != kind) {
        parser_error(parser, expected);
        return 0;
    }
    parser_advance(parser);
    return !parser->failed;
}

static int variable_exists(Parser *parser, Token name)
{
    size_t i;
    for (i = 0; i < parser->variable_count; i++) {
        if (parser->variables[i].length == name.length &&
            memcmp(parser->variables[i].name, name.start, name.length) == 0) {
            return 1;
        }
    }
    return 0;
}

static int parse_expression(Parser *parser);

static int parse_primary(Parser *parser)
{
    Token token = parser->token;

    if (token.kind == TOKEN_NUMBER) {
        fwrite(token.start, 1, token.length, parser->output);
        parser_advance(parser);
        return !parser->failed;
    }

    if (token.kind == TOKEN_IDENTIFIER) {
        if (!variable_exists(parser, token)) {
            parser_error(parser, "use of an undeclared variable");
            return 0;
        }
        fwrite(token.start, 1, token.length, parser->output);
        parser_advance(parser);
        return !parser->failed;
    }

    if (token.kind == TOKEN_LPAREN) {
        fputc('(', parser->output);
        parser_advance(parser);
        if (!parse_expression(parser) ||
            !parser_expect(parser, TOKEN_RPAREN, "expected ')'")) {
            return 0;
        }
        fputc(')', parser->output);
        return 1;
    }

    parser_error(parser, "expected a number, variable, or '('");
    return 0;
}

static int parse_unary(Parser *parser)
{
    if (parser->token.kind == TOKEN_PLUS ||
        parser->token.kind == TOKEN_MINUS) {
        char operation = parser->token.kind == TOKEN_PLUS ? '+' : '-';
        fputc(operation, parser->output);
        parser_advance(parser);
        return parse_unary(parser);
    }
    return parse_primary(parser);
}

static int parse_multiplication(Parser *parser)
{
    if (!parse_unary(parser)) {
        return 0;
    }
    while (parser->token.kind == TOKEN_STAR ||
           parser->token.kind == TOKEN_SLASH ||
           parser->token.kind == TOKEN_PERCENT) {
        TokenKind kind = parser->token.kind;
        char operation = kind == TOKEN_STAR ? '*' :
                         kind == TOKEN_SLASH ? '/' : '%';
        fprintf(parser->output, " %c ", operation);
        parser_advance(parser);
        if (!parse_unary(parser)) {
            return 0;
        }
    }
    return 1;
}

static int parse_expression(Parser *parser)
{
    if (!parse_multiplication(parser)) {
        return 0;
    }
    while (parser->token.kind == TOKEN_PLUS ||
           parser->token.kind == TOKEN_MINUS) {
        char operation =
            parser->token.kind == TOKEN_PLUS ? '+' : '-';
        fprintf(parser->output, " %c ", operation);
        parser_advance(parser);
        if (!parse_multiplication(parser)) {
            return 0;
        }
    }
    return 1;
}

static int parse_statement(Parser *parser)
{
    if (parser->token.kind == TOKEN_INT) {
        Token name;

        parser_advance(parser);
        if (parser->token.kind != TOKEN_IDENTIFIER) {
            parser_error(parser, "expected a variable name after 'int'");
            return 0;
        }
        name = parser->token;
        if (variable_exists(parser, name)) {
            parser_error(parser, "variable is already declared");
            return 0;
        }
        if (parser->variable_count == sizeof(parser->variables) /
                                      sizeof(parser->variables[0])) {
            parser_error(parser, "too many variables (limit is 128)");
            return 0;
        }
        parser_advance(parser);
        if (!parser_expect(parser, TOKEN_ASSIGN, "expected '='") ||
            fprintf(parser->output, "    int %.*s = ",
                    (int)name.length, name.start) < 0 ||
            !parse_expression(parser) ||
            !parser_expect(parser, TOKEN_SEMICOLON,
                           "expected ';' after declaration")) {
            return 0;
        }
        parser->variables[parser->variable_count].name = name.start;
        parser->variables[parser->variable_count].length = name.length;
        parser->variable_count++;
        fputs(";\n", parser->output);
        return 1;
    }

    if (parser->token.kind == TOKEN_IDENTIFIER) {
        Token name = parser->token;
        if (!variable_exists(parser, name)) {
            parser_error(parser, "assignment to an undeclared variable");
            return 0;
        }
        parser_advance(parser);
        if (!parser_expect(parser, TOKEN_ASSIGN, "expected '='") ||
            fprintf(parser->output, "    %.*s = ",
                    (int)name.length, name.start) < 0 ||
            !parse_expression(parser) ||
            !parser_expect(parser, TOKEN_SEMICOLON,
                           "expected ';' after assignment")) {
            return 0;
        }
        fputs(";\n", parser->output);
        return 1;
    }

    if (parser->token.kind == TOKEN_PRINT) {
        parser_advance(parser);
        if (!parser_expect(parser, TOKEN_LPAREN, "expected '(' after 'print'")) {
            return 0;
        }
        fputs("    printf(\"%d\\n\", ", parser->output);
        if (!parse_expression(parser) ||
            !parser_expect(parser, TOKEN_RPAREN, "expected ')'") ||
            !parser_expect(parser, TOKEN_SEMICOLON,
                           "expected ';' after print")) {
            return 0;
        }
        fputs(");\n", parser->output);
        return 1;
    }

    if (parser->token.kind == TOKEN_RETURN) {
        parser_advance(parser);
        fputs("    return ", parser->output);
        if (!parse_expression(parser) ||
            !parser_expect(parser, TOKEN_SEMICOLON,
                           "expected ';' after return")) {
            return 0;
        }
        fputs(";\n", parser->output);
        parser->has_return = 1;
        return 1;
    }

    parser_error(parser, "expected a declaration, assignment, print, or return");
    return 0;
}

static int parse_program(Parser *parser)
{
    if (!parser_expect(parser, TOKEN_INT, "expected 'int main()'") ||
        !parser_expect(parser, TOKEN_MAIN, "expected 'main'") ||
        !parser_expect(parser, TOKEN_LPAREN, "expected '('") ||
        !parser_expect(parser, TOKEN_RPAREN, "expected ')'") ||
        !parser_expect(parser, TOKEN_LBRACE, "expected '{'")) {
        return 0;
    }

    fputs("#include <stdio.h>\n\nint main(void)\n{\n", parser->output);
    while (!parser->failed && parser->token.kind != TOKEN_RBRACE &&
           parser->token.kind != TOKEN_EOF) {
        if (parser->has_return) {
            parser_error(parser, "'return' must be the final statement");
            return 0;
        }
        if (!parse_statement(parser)) {
            return 0;
        }
    }
    if (!parser_expect(parser, TOKEN_RBRACE, "expected '}'") ||
        !parser_expect(parser, TOKEN_EOF, "unexpected text after program")) {
        return 0;
    }
    if (!parser->has_return) {
        parser_error(parser, "program must end with a return statement");
        return 0;
    }
    fputs("}\n", parser->output);
    return 1;
}

static char *make_output_name(const char *input)
{
    const char *base_name = strrchr(input, '\\');
    const char *forward_slash = strrchr(input, '/');
    const char *extension;
    size_t stem_length;
    char *output;

    if (forward_slash != NULL &&
        (base_name == NULL || forward_slash > base_name)) {
        base_name = forward_slash;
    }
    base_name = base_name == NULL ? input : base_name + 1;
    extension = strrchr(base_name, '.');
    stem_length = extension == NULL
        ? strlen(input)
        : (size_t)(extension - input);
    output = malloc(stem_length + sizeof(".exe"));
    if (output == NULL) {
        return NULL;
    }
    memcpy(output, input, stem_length);
    memcpy(output + stem_length, ".exe", sizeof(".exe"));
    return output;
}

static char *quote_argument(const char *argument)
{
    size_t length = strlen(argument);
    char *quoted = malloc(length + 3);

    if (quoted == NULL) {
        return NULL;
    }
    quoted[0] = '"';
    memcpy(quoted + 1, argument, length);
    quoted[length + 1] = '"';
    quoted[length + 2] = '\0';
    return quoted;
}

static int run_gcc(const char *generated_source, const char *output)
{
    char *quoted_source = quote_argument(generated_source);
    char *quoted_output = quote_argument(output);
    char *gcc_args[8];
    intptr_t result;

    if (quoted_source == NULL || quoted_output == NULL) {
        fprintf(stderr, "compiler: could not allocate command arguments\n");
        free(quoted_source);
        free(quoted_output);
        return 1;
    }

    gcc_args[0] = "gcc";
    gcc_args[1] = "-std=c11";
    gcc_args[2] = "-Wall";
    gcc_args[3] = "-Wextra";
    gcc_args[4] = quoted_source;
    gcc_args[5] = "-o";
    gcc_args[6] = quoted_output;
    gcc_args[7] = NULL;
    result = _spawnvp(_P_WAIT, "gcc", (const char * const *)gcc_args);
    if (result == -1) {
        perror("compiler: could not start gcc");
        result = 1;
    }
    free(quoted_source);
    free(quoted_output);
    return (int)result;
}

static char *read_file(const char *path)
{
    FILE *file = fopen(path, "rb");
    long file_size;
    char *source;

    if (file == NULL) {
        perror(path);
        return NULL;
    }
    if (fseek(file, 0, SEEK_END) != 0 ||
        (file_size = ftell(file)) < 0 ||
        fseek(file, 0, SEEK_SET) != 0) {
        perror(path);
        fclose(file);
        return NULL;
    }
    source = malloc((size_t)file_size + 1);
    if (source == NULL) {
        perror("compiler: could not allocate source buffer");
        fclose(file);
        return NULL;
    }
    if (fread(source, 1, (size_t)file_size, file) != (size_t)file_size) {
        perror(path);
        free(source);
        fclose(file);
        return NULL;
    }
    source[file_size] = '\0';
    if (fclose(file) != 0) {
        perror(path);
        free(source);
        return NULL;
    }
    return source;
}

int main(int argc, char *argv[])
{
    char *source;
    char *generated_source;
    char *output;
    FILE *generated_file;
    Parser parser = {0};
    int success;

    if (argc < 2 || argc > 3) {
        fprintf(stderr, "Usage: %s <source.tc> [output.exe]\n", argv[0]);
        return 1;
    }

    source = read_file(argv[1]);
    if (source == NULL) {
        return 1;
    }
    generated_source = malloc(strlen(argv[1]) + sizeof(".generated.c"));
    output = argc == 3 ? NULL : make_output_name(argv[1]);
    if (generated_source == NULL || (argc == 2 && output == NULL)) {
        fprintf(stderr, "compiler: could not allocate filenames\n");
        free(source);
        free(generated_source);
        free(output);
        return 1;
    }
    strcpy(generated_source, argv[1]);
    strcat(generated_source, ".generated.c");
    if (argc == 3) {
        output = argv[2];
    }

    generated_file = fopen(generated_source, "wb");
    if (generated_file == NULL) {
        perror(generated_source);
        free(source);
        free(generated_source);
        if (argc == 2) {
            free(output);
        }
        return 1;
    }

    parser.lexer.source = source;
    parser.lexer.line = 1;
    parser.lexer.column = 1;
    parser.output = generated_file;
    parser_advance(&parser);
    success = !parser.failed && parse_program(&parser);
    if (fclose(generated_file) != 0) {
        perror(generated_source);
        success = 0;
    }
    free(source);

    if (!success) {
        remove(generated_source);
    } else {
        success = run_gcc(generated_source, output) == 0;
        if (success) {
            printf("Built %s\nGenerated C source: %s\n", output,
                   generated_source);
        } else {
            fprintf(stderr, "compiler: generated C source kept at %s\n",
                    generated_source);
        }
    }

    free(generated_source);
    if (argc == 2) {
        free(output);
    }
    return success ? 0 : 1;
}
