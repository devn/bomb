/* where a screen point (320x200) lands on a view's board */
void board_extent(int rule, int *w, int *h);
void screen_to_board(int rule, int sx, int sy, int *bx, int *by);
