/*
 * Terminal Spreadsheet in C
 * --------------------------
 * Grid: columns A-J, rows 1-20
 *
 * Examples:
 *   A1=5              -> puts 5 in cell A1
 *   B1=A1*2+3         -> formula using another cell
 *   C1=(A1+B1)/2      -> parentheses and division
 *   D1=-A1            -> negative value
 *   A1=               -> clears cell A1
 *   clear             -> clears the whole sheet
 *   help              -> shows help
 *   quit              -> exits
 *
 * Compile:  gcc -std=c99 -Wall -o sheet sheet.c
 * Run:      ./sheet          (Windows: sheet.exe)
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

#define ROWS       20
#define COLS       10
#define MAX_EXPR   64     /* max length of what the user types in a cell */
#define COL_WIDTH  10     /* width of each column when printing */

/* ---------- Data structure ---------- */

typedef struct {
    char expr[MAX_EXPR];  /* raw text, e.g. "5" or "A1*2+3" (may start with '=') */
    int  evaluating;      /* 1 while this cell is being calculated (cycle check) */
} Cell;

static Cell sheet[ROWS][COLS];

/* ---------- Parser state ---------- */

static const char *p;        /* current position in the expression being parsed */
static int parse_error;      /* set to 1 when the expression is invalid */

/* Forward declarations */
static double evaluate_cell(int row, int col, int *ok);
static double parse_expr(void);

/* ---------- Helper: skip spaces and tabs ---------- */

static void skip_spaces(void)
{
    while (*p == ' ' || *p == '\t')
        p++;
}

/* ---------- Parser: factor = number | cell ref | (expr) | -factor ---------- */

static double parse_factor(void)
{
    double v = 0.0;

    skip_spaces();

    /* Unary minus or plus */
    if (*p == '-') {
        p++;
        return -parse_factor();
    }
    if (*p == '+') {
        p++;
        return parse_factor();
    }

    /* Parenthesised expression */
    if (*p == '(') {
        p++;
        v = parse_expr();
        skip_spaces();
        if (*p == ')')
            p++;
        else
            parse_error = 1;      /* missing closing parenthesis */
        return v;
    }

    /* Number */
    if (isdigit((unsigned char)*p) || *p == '.') {
        char *end;
        v = strtod(p, &end);
        if (end == p)
            parse_error = 1;
        p = end;
        return v;
    }

    /* Cell reference such as A1, J20 */
    if (isalpha((unsigned char)*p)) {
        int col = toupper((unsigned char)*p) - 'A';
        const char *q = p + 1;
        int row = 0;
        int ok = 1;

        if (!isdigit((unsigned char)*q)) {
            parse_error = 1;
            return 0.0;
        }
        while (isdigit((unsigned char)*q)) {
            row = row * 10 + (*q - '0');
            if (row > ROWS)       /* avoid overflow on very long numbers */
                row = ROWS + 1;
            q++;
        }
        p = q;

        if (col < 0 || col >= COLS || row < 1 || row > ROWS) {
            parse_error = 1;
            return 0.0;
        }

        v = evaluate_cell(row - 1, col, &ok);
        if (!ok)
            parse_error = 1;
        return v;
    }

    /* Anything else is an error */
    parse_error = 1;
    return 0.0;
}

/* ---------- Parser: term = factor (('*' | '/') factor)* ---------- */

static double parse_term(void)
{
    double v = parse_factor();

    for (;;) {
        skip_spaces();
        if (*p == '*') {
            p++;
            v *= parse_factor();
        } else if (*p == '/') {
            double d;
            p++;
            d = parse_factor();
            if (d == 0.0) {       /* division by zero */
                parse_error = 1;
                return 0.0;
            }
            v /= d;
        } else {
            break;
        }
        if (parse_error)
            return 0.0;
    }
    return v;
}

/* ---------- Parser: expr = term (('+' | '-') term)* ---------- */

static double parse_expr(void)
{
    double v = parse_term();

    for (;;) {
        skip_spaces();
        if (*p == '+') {
            p++;
            v += parse_term();
        } else if (*p == '-') {
            p++;
            v -= parse_term();
        } else {
            break;
        }
        if (parse_error)
            return 0.0;
    }
    return v;
}

/* ---------- Calculate the value of one cell ---------- */

static double evaluate_cell(int row, int col, int *ok)
{
    Cell *cell = &sheet[row][col];
    const char *saved_p;
    int saved_err;
    double v;
    int err;

    *ok = 1;

    /* Empty cell counts as 0 */
    if (cell->expr[0] == '\0')
        return 0.0;

    /* Circular reference: A1=B1 and B1=A1 */
    if (cell->evaluating) {
        *ok = 0;
        return 0.0;
    }

    cell->evaluating = 1;

    /* Save parser state, because this function can be called recursively */
    saved_p = p;
    saved_err = parse_error;

    p = cell->expr;
    parse_error = 0;

    if (*p == '=')        /* allow the user to type "=" at the start */
        p++;

    v = parse_expr();
    skip_spaces();
    if (*p != '\0')       /* leftover junk, e.g. "5 5" */
        parse_error = 1;

    err = parse_error;

    /* Restore parser state */
    p = saved_p;
    parse_error = saved_err;
    cell->evaluating = 0;

    *ok = !err;
    return err ? 0.0 : v;
}

/* ---------- Store user input such as "B2=A1*3" ---------- */

static int set_cell(const char *line)
{
    const char *s = line;
    int col, row = 0;

    while (*s == ' ')
        s++;

    if (!isalpha((unsigned char)*s))
        return 0;
    col = toupper((unsigned char)*s) - 'A';
    s++;

    if (!isdigit((unsigned char)*s))
        return 0;
    while (isdigit((unsigned char)*s)) {
        row = row * 10 + (*s - '0');
        if (row > ROWS)
            row = ROWS + 1;
        s++;
    }

    while (*s == ' ')
        s++;
    if (*s != '=')
        return 0;
    s++;

    if (col < 0 || col >= COLS || row < 1 || row > ROWS)
        return 0;

    strncpy(sheet[row - 1][col].expr, s, MAX_EXPR - 1);
    sheet[row - 1][col].expr[MAX_EXPR - 1] = '\0';
    return 1;
}

/* ---------- Print the grid ---------- */

static void print_sheet(void)
{
    int r, c;

    printf("\n     ");
    for (c = 0; c < COLS; c++)
        printf("%-*c", COL_WIDTH, 'A' + c);
    printf("\n");

    for (r = 0; r < ROWS; r++) {
        printf("%3d  ", r + 1);
        for (c = 0; c < COLS; c++) {
            char buf[32];
            int ok = 1;
            double v = evaluate_cell(r, c, &ok);

            if (sheet[r][c].expr[0] == '\0')
                strcpy(buf, "");
            else if (!ok)
                strcpy(buf, "#ERR");
            else
                snprintf(buf, sizeof buf, "%.2f", v);

            printf("%-*s", COL_WIDTH, buf);
        }
        printf("\n");
    }
}

/* ---------- Help text ---------- */

static void print_help(void)
{
    printf("\nHow to use:\n");
    printf("  A1=5            put the number 5 in cell A1\n");
    printf("  B1=A1*2+3       formula using other cells\n");
    printf("  C1=(A1+B1)/2    parentheses and division\n");
    printf("  A1=             clear cell A1\n");
    printf("  clear           clear the whole sheet\n");
    printf("  help            show this help\n");
    printf("  quit            exit the program\n");
    printf("Operators: + - * /    Columns: A-%c    Rows: 1-%d\n",
           'A' + COLS - 1, ROWS);
}

/* ---------- Main loop ---------- */

int main(void)
{
    char line[256];

    printf("=== Terminal Spreadsheet ===\n");
    printf("Type 'help' for instructions.\n");
    print_sheet();

    for (;;) {
        printf("\n> ");
        if (fgets(line, sizeof line, stdin) == NULL)
            break;                       /* end of input (Ctrl+D / Ctrl+Z) */

        line[strcspn(line, "\r\n")] = '\0';   /* remove newline */

        if (strcmp(line, "quit") == 0 || strcmp(line, "q") == 0)
            break;

        if (strcmp(line, "help") == 0) {
            print_help();
            continue;
        }

        if (strcmp(line, "clear") == 0) {
            memset(sheet, 0, sizeof sheet);
            print_sheet();
            continue;
        }

        if (line[0] == '\0') {
            print_sheet();
            continue;
        }

        if (set_cell(line))
            print_sheet();
        else
            printf("Invalid input. Use a format like A1=5 or B2=A1*3. Type 'help'.\n");
    }

    printf("Goodbye!\n");
    return 0;
}