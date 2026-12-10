/*
 * FujiNet Books: the page to go to, asked for (G, the book menu's "go to page"): a number, or a percent of the
 * book ("50%"). Included by each record that asks (page.c, contents.c): a record can't call another's code, and
 * two can't both export it.
 */

static unsigned ask_page(void)
{
    static char answer[6];
    unsigned long n;

    answer[0] = 0;
    sprintf(row, "Go to page 1-%u, or a percent: 50%%", pages);
    if (!ui_ask(row, answer, sizeof(answer) - 1) || !answer[0])
        return 0;
    n = atoi(answer);
    if (strchr(answer, '%'))
        n = n * pages / 100;
    if (n < 1)
        n = 1;
    if (n > pages)
        n = pages;
    return (unsigned)n;
}
