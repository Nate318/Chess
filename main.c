#include <SDL2/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>
#include <string.h>
#include <limits.h>
#include <math.h>

#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"

// --- CONFIGURACIÓN ---
#define BOARD_SIZE 480
#define BAR_WIDTH 40
#define SCREEN_WIDTH (BOARD_SIZE + BAR_WIDTH)
#define SCREEN_HEIGHT 480
#define TILE_SIZE 60
#define AI_DEPTH 3      // Profundidad de la IA al jugar (3 es rápido y decente)
#define BAR_DEPTH 3     // Profundidad de la barra de análisis

// --- COLORES ---
#define C_LIGHT_R 240
#define C_LIGHT_G 217
#define C_LIGHT_B 181
#define C_DARK_R 181
#define C_DARK_G 136
#define C_DARK_B 99
#define C_HIGH_R 186
#define C_HIGH_G 202
#define C_HIGH_B 68   
#define C_MOVE_R 246
#define C_MOVE_G 246
#define C_MOVE_B 105
#define C_CHECK_R 255
#define C_CHECK_G 80
#define C_CHECK_B 80
#define C_MARK_R 235
#define C_MARK_G 97
#define C_MARK_B 80
#define C_ARROW_R 255 
#define C_ARROW_G 170
#define C_ARROW_B 0

// --- ESTRUCTURAS ---
typedef enum { EMPTY, PAWN, KNIGHT, BISHOP, ROOK, QUEEN, KING } PieceType;
typedef enum { NONE, WHITE, BLACK } PieceColor;
typedef enum { MV_NORMAL, MV_CASTLE_K, MV_CASTLE_Q, MV_EN_PASSANT, MV_PROMOTE_Q, MV_PROMOTE_R, MV_PROMOTE_B, MV_PROMOTE_N } MoveType;
typedef enum { MODE_PVP, MODE_PVE } GameMode; // NUEVO: Modos de juego

typedef struct { PieceType type; PieceColor color; } Piece;
typedef struct { int r1, c1, r2, c2; MoveType special; int score; } Move;
typedef struct { int r, c; } Square;
typedef struct { int r1, c1, r2, c2; } Arrow;

typedef struct {
    Piece board[8][8];
    PieceColor turn;
    bool w_king_castle, w_queen_castle, b_king_castle, b_queen_castle;
    int en_passant_col;
} GameState;

// --- GLOBALES ---
Move legal_moves[1024]; int legal_move_count = 0;
Move pseudo_moves[1024]; int pseudo_count = 0;
SDL_Window* gWindow = NULL;
SDL_Renderer* gRenderer = NULL;
SDL_Texture* gTextures[3][7]; 

// Visual
Square marked_squares[64]; int marked_count = 0;
Arrow user_arrows[64]; int arrow_count = 0;
bool is_right_dragging = false;
Square drag_start = {-1, -1};
Square drag_current = {-1, -1};

// Estado
float current_eval = 0.0f;
GameMode current_mode = MODE_PVP; // Por defecto

// --- TABLAS POSICIONALES ---
const int piece_val[] = { 0, 100, 320, 330, 500, 900, 20000 };
const int PAWN_TABLE[64] = { 0,0,0,0,0,0,0,0, 50,50,50,50,50,50,50,50, 10,10,20,30,30,20,10,10, 5,5,10,25,25,10,5,5, 0,0,0,20,20,0,0,0, 5,-5,-10,0,0,-10,-5,5, 5,10,10,-20,-20,10,10,5, 0,0,0,0,0,0,0,0 };
const int KNIGHT_TABLE[64] = { -50,-40,-30,-30,-30,-30,-40,-50, -40,-20,0,0,0,0,-20,-40, -30,0,10,15,15,10,0,-30, -30,5,15,20,20,15,5,-30, -30,0,15,20,20,15,0,-30, -30,5,10,15,15,10,5,-30, -40,-20,0,5,5,0,-20,-40, -50,-40,-30,-30,-30,-30,-40,-50 };
const int BISHOP_TABLE[64] = { -20,-10,-10,-10,-10,-10,-10,-20, -10,0,0,0,0,0,0,-10, -10,0,5,10,10,5,0,-10, -10,5,5,10,10,5,5,-10, -10,0,10,10,10,10,0,-10, -10,10,10,10,10,10,10,-10, -10,5,0,0,0,0,5,-10, -20,-10,-10,-10,-10,-10,-10,-20 };
const int ROOK_TABLE[64] = { 0,0,0,0,0,0,0,0, 5,10,10,10,10,10,10,5, -5,0,0,0,0,0,0,-5, -5,0,0,0,0,0,0,-5, -5,0,0,0,0,0,0,-5, -5,0,0,0,0,0,0,-5, -5,0,0,0,0,0,0,-5, 0,0,0,5,5,0,0,0 };
const int QUEEN_TABLE[64] = { -20,-10,-10,-5,-5,-10,-10,-20, -10,0,0,0,0,0,0,-10, -10,0,5,5,5,5,0,-10, -5,0,5,5,5,5,0,-5, 0,0,5,5,5,5,0,-5, -10,5,5,5,5,5,0,-10, -10,0,5,0,0,0,0,-10, -20,-10,-10,-5,-5,-10,-10,-20 };

// --- CARGA ---
SDL_Texture* loadTexture(const char* path) {
    int w, h, n; unsigned char* data = stbi_load(path, &w, &h, &n, STBI_rgb_alpha);
    if (!data) return NULL;
    Uint32 rmask, gmask, bmask, amask;
    #if SDL_BYTEORDER == SDL_BIG_ENDIAN
        rmask=0xff000000; gmask=0x00ff0000; bmask=0x0000ff00; amask=0x000000ff;
    #else
        rmask=0x000000ff; gmask=0x0000ff00; bmask=0x00ff0000; amask=0xff000000;
    #endif
    SDL_Surface* surf = SDL_CreateRGBSurfaceFrom(data, w, h, 32, 4*w, rmask, gmask, bmask, amask);
    SDL_Texture* tex = SDL_CreateTextureFromSurface(gRenderer, surf);
    SDL_FreeSurface(surf); stbi_image_free(data);
    return tex;
}

// --- LOGICA AJEDREZ BASICA ---
bool is_valid(int r, int c) { return r>=0 && r<8 && c>=0 && c<8; }
void add_move(int r1, int c1, int r2, int c2, MoveType type) { pseudo_moves[pseudo_count++] = (Move){r1, c1, r2, c2, type, 0}; }

bool is_square_attacked(GameState* s, int r, int c, PieceColor attacker) {
    int dir = (attacker == WHITE) ? 1 : -1;
    if (is_valid(r+dir, c-1) && s->board[r+dir][c-1].type==PAWN && s->board[r+dir][c-1].color==attacker) return true;
    if (is_valid(r+dir, c+1) && s->board[r+dir][c+1].type==PAWN && s->board[r+dir][c+1].color==attacker) return true;
    int kh[] = {-2,-1, -2,1, -1,-2, -1,2, 1,-2, 1,2, 2,-1, 2,1};
    for(int i=0; i<16; i+=2) { int nr=r+kh[i], nc=c+kh[i+1]; if(is_valid(nr,nc) && s->board[nr][nc].type==KNIGHT && s->board[nr][nc].color==attacker) return true; }
    int dirs[] = {-1,0, 1,0, 0,-1, 0,1, -1,-1, -1,1, 1,-1, 1,1};
    for(int i=0; i<16; i+=2) {
        int nr=r+dirs[i], nc=c+dirs[i+1];
        while(is_valid(nr,nc)) {
            Piece p = s->board[nr][nc];
            if(p.type != EMPTY) {
                if(p.color == attacker) {
                    bool ortho = (i < 8);
                    if(ortho && (p.type==ROOK || p.type==QUEEN)) return true;
                    if(!ortho && (p.type==BISHOP || p.type==QUEEN)) return true;
                } break; 
            } nr += dirs[i]; nc += dirs[i+1];
        }
    }
    for(int dr=-1; dr<=1; dr++) for(int dc=-1; dc<=1; dc++) { if(!dr&&!dc)continue; int nr=r+dr, nc=c+dc; if(is_valid(nr,nc) && s->board[nr][nc].type==KING && s->board[nr][nc].color==attacker) return true; }
    return false;
}

bool find_king(GameState* s, PieceColor color, int* kr, int* kc) {
    for(int r=0; r<8; r++) for(int c=0; c<8; c++) if(s->board[r][c].type==KING && s->board[r][c].color==color) { *kr=r; *kc=c; return true; }
    return false;
}
bool is_in_check(GameState* s, PieceColor color) {
    int kr, kc; if(!find_king(s, color, &kr, &kc)) return false;
    return is_square_attacked(s, kr, kc, (color==WHITE)?BLACK:WHITE);
}

// Generadores
void add_pawn_move_complex(int r1, int c1, int r2, int c2) {
    if(r2 == 0 || r2 == 7) {
        add_move(r1, c1, r2, c2, MV_PROMOTE_Q);
        add_move(r1, c1, r2, c2, MV_PROMOTE_R);
        add_move(r1, c1, r2, c2, MV_PROMOTE_B);
        add_move(r1, c1, r2, c2, MV_PROMOTE_N);
    } else {
        add_move(r1, c1, r2, c2, MV_NORMAL);
    }
}
void get_pawn_moves(GameState* s, int r, int c, PieceColor mc) {
    int dir = (mc == WHITE) ? -1 : 1; int start = (mc == WHITE) ? 6 : 1; PieceColor ec = (mc == WHITE) ? BLACK : WHITE;
    if(is_valid(r+dir, c) && s->board[r+dir][c].type == EMPTY) {
        add_pawn_move_complex(r, c, r+dir, c);
        if(r == start && s->board[r+(2*dir)][c].type == EMPTY) add_move(r, c, r+(2*dir), c, MV_NORMAL);
    }
    if(is_valid(r+dir, c-1) && s->board[r+dir][c-1].color == ec) add_pawn_move_complex(r, c, r+dir, c-1);
    if(is_valid(r+dir, c+1) && s->board[r+dir][c+1].color == ec) add_pawn_move_complex(r, c, r+dir, c+1);
    if(s->en_passant_col != -1 && r == ((mc==WHITE)?3:4)) {
        if(c-1 == s->en_passant_col) add_move(r, c, r+dir, c-1, MV_EN_PASSANT);
        if(c+1 == s->en_passant_col) add_move(r, c, r+dir, c+1, MV_EN_PASSANT);
    }
}
void get_castling(GameState* s, int r, int c, PieceColor mc) {
    if(is_in_check(s, mc)) return;
    bool k=(mc==WHITE)?s->w_king_castle:s->b_king_castle; bool q=(mc==WHITE)?s->w_queen_castle:s->b_queen_castle;
    int row=(mc==WHITE)?7:0; PieceColor ec=(mc==WHITE)?BLACK:WHITE;
    if(k && s->board[row][5].type==EMPTY && s->board[row][6].type==EMPTY && !is_square_attacked(s,row,5,ec) && !is_square_attacked(s,row,6,ec)) add_move(r,c,row,6,MV_CASTLE_K);
    if(q && s->board[row][1].type==EMPTY && s->board[row][2].type==EMPTY && s->board[row][3].type==EMPTY && !is_square_attacked(s,row,2,ec) && !is_square_attacked(s,row,3,ec)) add_move(r,c,row,2,MV_CASTLE_Q);
}
void get_slider(GameState* s, int r, int c, int dx, int dy, PieceColor mc) {
    int nr=r+dx, nc=c+dy;
    while(is_valid(nr,nc)) { if(s->board[nr][nc].type==EMPTY) add_move(r,c,nr,nc, MV_NORMAL); else { if(s->board[nr][nc].color!=mc) add_move(r,c,nr,nc, MV_NORMAL); break; } nr+=dx; nc+=dy; }
}
void get_knight(GameState* s, int r, int c, PieceColor mc) {
    int o[]={-2,-1,-2,1,-1,-2,-1,2,1,-2,1,2,2,-1,2,1}; for(int i=0;i<16;i+=2) { int nr=r+o[i],nc=c+o[i+1]; if(is_valid(nr,nc) && s->board[nr][nc].color!=mc) add_move(r,c,nr,nc, MV_NORMAL); }
}
void get_king(GameState* s, int r, int c, PieceColor mc) {
    for(int dr=-1;dr<=1;dr++) for(int dc=-1;dc<=1;dc++) { if(!dr&&!dc)continue; int nr=r+dr,nc=c+dc; if(is_valid(nr,nc) && s->board[nr][nc].color!=mc) add_move(r,c,nr,nc, MV_NORMAL); } get_castling(s,r,c,mc);
}

void make_move(GameState* s, Move m) {
    Piece p = s->board[m.r1][m.c1]; s->board[m.r2][m.c2] = p; s->board[m.r1][m.c1] = (Piece){EMPTY, NONE};
    int old_ep = s->en_passant_col; s->en_passant_col = -1;
    if(p.type == PAWN && abs(m.r2 - m.r1) == 2) s->en_passant_col = m.c1;
    if(m.special == MV_EN_PASSANT) s->board[(p.color==WHITE)?m.r2+1:m.r2-1][m.c2] = (Piece){EMPTY,NONE};
    else if(m.special == MV_PROMOTE_Q) s->board[m.r2][m.c2].type = QUEEN;
    else if(m.special == MV_PROMOTE_R) s->board[m.r2][m.c2].type = ROOK;
    else if(m.special == MV_PROMOTE_B) s->board[m.r2][m.c2].type = BISHOP;
    else if(m.special == MV_PROMOTE_N) s->board[m.r2][m.c2].type = KNIGHT;
    else if(m.special == MV_CASTLE_K) { s->board[m.r1][5]=s->board[m.r1][7]; s->board[m.r1][7]=(Piece){EMPTY,NONE}; }
    else if(m.special == MV_CASTLE_Q) { s->board[m.r1][3]=s->board[m.r1][0]; s->board[m.r1][0]=(Piece){EMPTY,NONE}; }
    if(p.type==KING) { if(p.color==WHITE) s->w_king_castle=s->w_queen_castle=false; else s->b_king_castle=s->b_queen_castle=false; }
    if(p.type==ROOK) { if(m.r1==7&&m.c1==0)s->w_queen_castle=false; if(m.r1==7&&m.c1==7)s->w_king_castle=false; if(m.r1==0&&m.c1==0)s->b_queen_castle=false; if(m.r1==0&&m.c1==7)s->b_king_castle=false; }
}

void generate_legal_moves(GameState* s, Move* target_array, int* count) {
    pseudo_count = 0; *count = 0; PieceColor mc = s->turn;
    for(int r=0; r<8; r++) for(int c=0; c<8; c++) if(s->board[r][c].color == mc) {
        PieceType t = s->board[r][c].type;
        if(t==PAWN) get_pawn_moves(s,r,c,mc); else if(t==KNIGHT) get_knight(s,r,c,mc); else if(t==KING) get_king(s,r,c,mc);
        else if(t==BISHOP) { get_slider(s,r,c,-1,-1,mc); get_slider(s,r,c,-1,1,mc); get_slider(s,r,c,1,-1,mc); get_slider(s,r,c,1,1,mc); }
        else if(t==ROOK) { get_slider(s,r,c,-1,0,mc); get_slider(s,r,c,1,0,mc); get_slider(s,r,c,0,-1,mc); get_slider(s,r,c,0,1,mc); }
        else if(t==QUEEN) { get_slider(s,r,c,-1,-1,mc); get_slider(s,r,c,-1,1,mc); get_slider(s,r,c,1,-1,mc); get_slider(s,r,c,1,1,mc); get_slider(s,r,c,-1,0,mc); get_slider(s,r,c,1,0,mc); get_slider(s,r,c,0,-1,mc); get_slider(s,r,c,0,1,mc); }
    }
    for(int i=0; i<pseudo_count; i++) {
        GameState temp = *s; make_move(&temp, pseudo_moves[i]);
        if(!is_in_check(&temp, mc)) target_array[(*count)++] = pseudo_moves[i];
    }
}

// --- EVALUACIÓN MEJORADA ---
#define BON_BISHOP_PAIR 30
#define BON_ROOK_OPEN_FILE 25
#define PEN_DOUBLED_PAWN -20
#define PEN_HUNG_PIECE -200 
#define BON_CENTER_CONTROL 15

int evaluate_board(GameState* s) {
    int score = 0;
    int w_bishops = 0, b_bishops = 0;
    int w_pawns_col[8] = {0}, b_pawns_col[8] = {0}; 
    for(int r=0; r<8; r++) for(int c=0; c<8; c++) { if(s->board[r][c].type == PAWN) { if(s->board[r][c].color == WHITE) w_pawns_col[c]++; else b_pawns_col[c]++; } }

    for(int r=0; r<8; r++) for(int c=0; c<8; c++) {
        Piece p = s->board[r][c]; if(p.type == EMPTY) continue;
        int material = piece_val[p.type];
        int idx = (p.color == WHITE) ? (r*8 + c) : ((7-r)*8 + c);
        int pos_bonus = 0;
        switch(p.type) {
            case PAWN:   pos_bonus = PAWN_TABLE[idx]; break;
            case KNIGHT: pos_bonus = KNIGHT_TABLE[idx]; break;
            case BISHOP: pos_bonus = BISHOP_TABLE[idx]; if(p.color==WHITE) w_bishops++; else b_bishops++; break;
            case ROOK:   pos_bonus = ROOK_TABLE[idx]; break;
            case QUEEN:  pos_bonus = QUEEN_TABLE[idx]; break;
            default: break;
        }
        int tactical = 0;
        if((r>=3 && r<=4 && c>=3 && c<=4) && (p.type==PAWN || p.type==KNIGHT)) tactical += BON_CENTER_CONTROL;
        if(p.type == QUEEN || p.type == ROOK) {
            PieceColor enemy = (p.color == WHITE) ? BLACK : WHITE;
            if(is_square_attacked(s, r, c, enemy)) tactical += PEN_HUNG_PIECE; 
        }
        if(p.type == PAWN) { if((p.color==WHITE && w_pawns_col[c]>1) || (p.color==BLACK && b_pawns_col[c]>1)) tactical += PEN_DOUBLED_PAWN; }
        if(p.type == ROOK) { if((p.color==WHITE && w_pawns_col[c]==0) || (p.color==BLACK && b_pawns_col[c]==0)) tactical += BON_ROOK_OPEN_FILE; }

        if(p.color == WHITE) score += (material + pos_bonus + tactical);
        else score -= (material + pos_bonus + tactical);
    }
    if (w_bishops >= 2) score += BON_BISHOP_PAIR;
    if (b_bishops >= 2) score -= BON_BISHOP_PAIR;
    return score;
}

// --- QUIESCENCE ---
int quiescence(GameState* s, int alpha, int beta, int color_mult) {
    int stand_pat = color_mult * evaluate_board(s);
    if (stand_pat >= beta) return beta;
    if (alpha < stand_pat) alpha = stand_pat;
    Move moves[256]; int count = 0; generate_legal_moves(s, moves, &count);
    // MVV-LVA Sort
    for(int i=0; i<count; i++) {
        if(s->board[moves[i].r2][moves[i].c2].type != EMPTY) 
            moves[i].score = 1000 + piece_val[s->board[moves[i].r2][moves[i].c2].type] - piece_val[s->board[moves[i].r1][moves[i].c1].type]/10;
        else moves[i].score = 0;
    }
    for(int i=0; i<count-1; i++) for(int j=0; j<count-i-1; j++) if(moves[j].score < moves[j+1].score) { Move t=moves[j]; moves[j]=moves[j+1]; moves[j+1]=t; }

    for(int i=0; i<count; i++) {
        if(s->board[moves[i].r2][moves[i].c2].type != EMPTY || moves[i].special == MV_EN_PASSANT || moves[i].special >= MV_PROMOTE_Q) {
            GameState next = *s; make_move(&next, moves[i]); next.turn = (s->turn == WHITE) ? BLACK : WHITE;
            int score = -quiescence(&next, -beta, -alpha, -color_mult);
            if (score >= beta) return beta;
            if (score > alpha) alpha = score;
        }
    }
    return alpha;
}

// --- NEGAMAX ---
int negamax(GameState* s, int depth, int alpha, int beta, int color_mult) {
    if (depth == 0) return quiescence(s, alpha, beta, color_mult);
    Move moves[256]; int count = 0; generate_legal_moves(s, moves, &count);
    if (count == 0) { if (is_in_check(s, s->turn)) return -100000 + (BAR_DEPTH - depth); return 0; }
    
    // Sort
    for(int i=0; i<count; i++) {
        if(s->board[moves[i].r2][moves[i].c2].type != EMPTY) moves[i].score = 1000; else moves[i].score = 0;
    }
    for(int i=0; i<count-1; i++) for(int j=0; j<count-i-1; j++) if(moves[j].score < moves[j+1].score) { Move t=moves[j]; moves[j]=moves[j+1]; moves[j+1]=t; }

    int max_eval = -INT_MAX;
    for (int i = 0; i < count; i++) {
        GameState next = *s; make_move(&next, moves[i]); next.turn = (s->turn == WHITE) ? BLACK : WHITE;
        int eval = -negamax(&next, depth - 1, -beta, -alpha, -color_mult);
        if (eval > max_eval) max_eval = eval;
        if (eval > alpha) alpha = eval;
        if (alpha >= beta) break; 
    }
    return max_eval;
}

// --- AI HELPER: OBTENER MEJOR JUGADA ---
Move get_best_move(GameState* s) {
    Move moves[256]; int count = 0;
    generate_legal_moves(s, moves, &count);
    
    // Sort básico
    for(int i=0; i<count; i++) {
        if(s->board[moves[i].r2][moves[i].c2].type != EMPTY) moves[i].score = 1000; else moves[i].score = 0;
    }
    for(int i=0; i<count-1; i++) for(int j=0; j<count-i-1; j++) if(moves[j].score < moves[j+1].score) { Move t=moves[j]; moves[j]=moves[j+1]; moves[j+1]=t; }

    Move best = moves[0];
    int max_eval = -INT_MAX;
    int color_mult = (s->turn == WHITE) ? 1 : -1;

    for(int i=0; i<count; i++) {
        GameState next = *s;
        make_move(&next, moves[i]);
        next.turn = (s->turn == WHITE) ? BLACK : WHITE;
        int eval = -negamax(&next, AI_DEPTH - 1, -INT_MAX, INT_MAX, -color_mult);
        if(eval > max_eval) {
            max_eval = eval;
            best = moves[i];
        }
    }
    return best;
}

void update_analysis(GameState* s) {
    int color_mult = (s->turn == WHITE) ? 1 : -1;
    int eval = negamax(s, BAR_DEPTH, -INT_MAX, INT_MAX, color_mult);
    current_eval = (s->turn == WHITE) ? eval : -eval;
    char title[100]; sprintf(title, "Ajedrez C | Eval: %.2f", current_eval/100.0f);
    SDL_SetWindowTitle(gWindow, title);
}

// --- DIBUJO ---
void clear_map() { marked_count = 0; arrow_count = 0; }
void toggle_mark(int r, int c) { for(int i=0; i<marked_count; i++) if(marked_squares[i].r==r && marked_squares[i].c==c) { marked_squares[i]=marked_squares[--marked_count]; return; } marked_squares[marked_count++] = (Square){r, c}; }
void add_arrow(int r1, int c1, int r2, int c2) { if(r1==r2 && c1==c2) return; for(int i=0; i<arrow_count; i++) if(user_arrows[i].r1==r1 && user_arrows[i].c1==c1 && user_arrows[i].r2==r2 && user_arrows[i].c2==c2) { user_arrows[i]=user_arrows[--arrow_count]; return; } user_arrows[arrow_count++] = (Arrow){r1, c1, r2, c2}; }

void draw_thick_line(SDL_Renderer* ren, int x1, int y1, int x2, int y2, int thickness) {
    for(int i=0; i<thickness; i++) { int off = i - thickness/2; SDL_RenderDrawLine(ren, x1+off, y1+off, x2+off, y2+off); SDL_RenderDrawLine(ren, x1+off, y1-off, x2+off, y2-off); }
}
void draw_arrow_visual(int r1, int c1, int r2, int c2, bool is_ghost) {
    int x1 = c1 * TILE_SIZE + TILE_SIZE/2; int y1 = r1 * TILE_SIZE + TILE_SIZE/2;
    int x2 = c2 * TILE_SIZE + TILE_SIZE/2; int y2 = r2 * TILE_SIZE + TILE_SIZE/2;
    if(is_ghost) SDL_SetRenderDrawColor(gRenderer, C_ARROW_R, C_ARROW_G, C_ARROW_B, 128); else SDL_SetRenderDrawColor(gRenderer, C_ARROW_R, C_ARROW_G, C_ARROW_B, 200);
    draw_thick_line(gRenderer, x1, y1, x2, y2, 4);
    int h = 16; SDL_Rect head = {x2 - h/2, y2 - h/2, h, h}; SDL_RenderFillRect(gRenderer, &head);
}
void draw_eval_bar() {
    SDL_Rect bg = {BOARD_SIZE, 0, BAR_WIDTH, SCREEN_HEIGHT}; SDL_SetRenderDrawColor(gRenderer, 50, 50, 50, 255); SDL_RenderFillRect(gRenderer, &bg);
    float score = current_eval; if(score > 1000) score = 1000; if(score < -1000) score = -1000;
    float percent = (score + 1000.0f) / 2000.0f; int h = (int)(SCREEN_HEIGHT * percent);
    SDL_Rect w_bar = {BOARD_SIZE, SCREEN_HEIGHT - h, BAR_WIDTH, h}; SDL_SetRenderDrawColor(gRenderer, 240, 240, 240, 255); SDL_RenderFillRect(gRenderer, &w_bar);
    SDL_SetRenderDrawColor(gRenderer, 100, 100, 100, 255); SDL_RenderDrawLine(gRenderer, BOARD_SIZE, SCREEN_HEIGHT/2, SCREEN_WIDTH, SCREEN_HEIGHT/2);
}

void draw(GameState* s, int sr, int sc) {
    SDL_SetRenderDrawColor(gRenderer, 30,30,30,255); SDL_RenderClear(gRenderer);
    for(int r=0;r<8;r++) for(int c=0;c<8;c++) {
        SDL_Rect rect={c*TILE_SIZE,r*TILE_SIZE,TILE_SIZE,TILE_SIZE};
        if((r+c)%2==0) SDL_SetRenderDrawColor(gRenderer, C_LIGHT_R,C_LIGHT_G,C_LIGHT_B,255); else SDL_SetRenderDrawColor(gRenderer, C_DARK_R,C_DARK_G,C_DARK_B,255); SDL_RenderFillRect(gRenderer, &rect);
        if(r==sr && c==sc) { SDL_SetRenderDrawColor(gRenderer, C_HIGH_R,C_HIGH_G,C_HIGH_B,200); SDL_RenderFillRect(gRenderer, &rect); }
    }
    for(int i=0; i<marked_count; i++) { SDL_Rect rect={marked_squares[i].c*TILE_SIZE, marked_squares[i].r*TILE_SIZE, TILE_SIZE, TILE_SIZE}; SDL_SetRenderDrawColor(gRenderer, C_MARK_R, C_MARK_G, C_MARK_B, 180); SDL_RenderFillRect(gRenderer, &rect); }
    if(is_in_check(s, s->turn)) { int kr, kc; if(find_king(s, s->turn, &kr, &kc)) { SDL_Rect r = {kc*TILE_SIZE, kr*TILE_SIZE, TILE_SIZE, TILE_SIZE}; SDL_SetRenderDrawColor(gRenderer, C_CHECK_R, C_CHECK_G, C_CHECK_B, 200); SDL_RenderFillRect(gRenderer, &r); } }
    if(sr!=-1) for(int i=0; i<legal_move_count; i++) if(legal_moves[i].r1==sr && legal_moves[i].c1==sc) { Move m = legal_moves[i]; SDL_Rect r = {m.c2*TILE_SIZE, m.r2*TILE_SIZE, TILE_SIZE, TILE_SIZE}; SDL_SetRenderDrawColor(gRenderer, C_MOVE_R,C_MOVE_G,C_MOVE_B,180); if(s->board[m.r2][m.c2].type != EMPTY || m.special == MV_EN_PASSANT || m.special >= MV_PROMOTE_Q) SDL_RenderFillRect(gRenderer, &r); else { int off=TILE_SIZE/3; SDL_Rect sm={r.x+off, r.y+off, r.w-(off*2), r.h-(off*2)}; SDL_RenderFillRect(gRenderer, &sm); } }
    for(int r=0;r<8;r++) for(int c=0;c<8;c++) { Piece p=s->board[r][c]; if(p.type!=EMPTY) { SDL_Rect dest={c*TILE_SIZE,r*TILE_SIZE,TILE_SIZE,TILE_SIZE}; SDL_RenderCopy(gRenderer, gTextures[p.color][p.type], NULL, &dest); } }
    for(int i=0; i<arrow_count; i++) draw_arrow_visual(user_arrows[i].r1, user_arrows[i].c1, user_arrows[i].r2, user_arrows[i].c2, false);
    if(is_right_dragging) draw_arrow_visual(drag_start.r, drag_start.c, drag_current.r, drag_current.c, true);
    draw_eval_bar();
    SDL_RenderPresent(gRenderer);
}

// --- UI SELECCIÓN ---
MoveType get_promotion_choice(int color) {
    int mx, my;
    bool choosing = true;
    MoveType chosen = MV_NORMAL;
    while(choosing) {
        SDL_Event e;
        while(SDL_PollEvent(&e)) {
            if(e.type == SDL_QUIT) exit(0);
            if(e.type == SDL_MOUSEBUTTONDOWN) {
                mx=e.button.x; my=e.button.y;
                int start_x = (SCREEN_WIDTH - 240)/2;
                int start_y = (SCREEN_HEIGHT - 60)/2;
                if(my >= start_y && my <= start_y+60) {
                    if(mx>=start_x && mx<start_x+60) chosen=MV_PROMOTE_Q;
                    else if(mx>=start_x+60 && mx<start_x+120) chosen=MV_PROMOTE_R;
                    else if(mx>=start_x+120 && mx<start_x+180) chosen=MV_PROMOTE_B;
                    else if(mx>=start_x+180 && mx<start_x+240) chosen=MV_PROMOTE_N;
                }
                if(chosen!=MV_NORMAL) choosing=false;
            }
        }
        // Dibujar overlay
        SDL_SetRenderDrawColor(gRenderer, 50,50,50,255);
        SDL_Rect bg = {(SCREEN_WIDTH - 240)/2 - 10, (SCREEN_HEIGHT - 60)/2 - 10, 260, 80};
        SDL_RenderFillRect(gRenderer, &bg);
        int sx = (SCREEN_WIDTH - 240)/2; int sy = (SCREEN_HEIGHT - 60)/2;
        SDL_Rect rQ={sx,sy,60,60}, rR={sx+60,sy,60,60}, rB={sx+120,sy,60,60}, rN={sx+180,sy,60,60};
        SDL_SetRenderDrawColor(gRenderer, 200,200,200,255);
        SDL_RenderFillRect(gRenderer, &rQ); SDL_RenderFillRect(gRenderer, &rR); SDL_RenderFillRect(gRenderer, &rB); SDL_RenderFillRect(gRenderer, &rN);
        SDL_RenderCopy(gRenderer, gTextures[color][QUEEN], NULL, &rQ);
        SDL_RenderCopy(gRenderer, gTextures[color][ROOK], NULL, &rR);
        SDL_RenderCopy(gRenderer, gTextures[color][BISHOP], NULL, &rB);
        SDL_RenderCopy(gRenderer, gTextures[color][KNIGHT], NULL, &rN);
        SDL_RenderPresent(gRenderer);
        SDL_Delay(10);
    }
    return chosen;
}

// Menú de Inicio Simple
void select_game_mode() {
    bool selected = false;
    while(!selected) {
        SDL_Event e;
        while(SDL_PollEvent(&e)) {
            if(e.type == SDL_QUIT) exit(0);
            if(e.type == SDL_MOUSEBUTTONDOWN) {
                int mx = e.button.x; int my = e.button.y;
                // Botón Arriba: PvP
                if(mx > 100 && mx < 380 && my > 100 && my < 200) { current_mode = MODE_PVP; selected = true; }
                // Botón Abajo: PvE (IA)
                if(mx > 100 && mx < 380 && my > 280 && my < 380) { current_mode = MODE_PVE; selected = true; }
            }
        }
        SDL_SetRenderDrawColor(gRenderer, 40,40,40,255); SDL_RenderClear(gRenderer);
        
        // Botón PvP
        SDL_Rect b1 = {100, 100, 280, 100};
        SDL_SetRenderDrawColor(gRenderer, 100, 200, 100, 255); // Verde
        SDL_RenderFillRect(gRenderer, &b1);
        
        // Botón PvE
        SDL_Rect b2 = {100, 280, 280, 100};
        SDL_SetRenderDrawColor(gRenderer, 200, 100, 100, 255); // Rojo
        SDL_RenderFillRect(gRenderer, &b2);

        // Iconos Simples (Reyes)
        SDL_Rect i1 = {150, 120, 60, 60}; SDL_Rect i2 = {270, 120, 60, 60};
        SDL_RenderCopy(gRenderer, gTextures[WHITE][KING], NULL, &i1);
        SDL_RenderCopy(gRenderer, gTextures[BLACK][KING], NULL, &i2);

        SDL_Rect i3 = {150, 300, 60, 60}; SDL_Rect i4 = {270, 300, 60, 60};
        SDL_RenderCopy(gRenderer, gTextures[WHITE][KING], NULL, &i3);
        // Para la IA usamos una Torre negra (representando la maquina/castillo)
        SDL_RenderCopy(gRenderer, gTextures[BLACK][ROOK], NULL, &i4);

        SDL_RenderPresent(gRenderer);
        SDL_Delay(10);
    }
}

// --- MAIN ---
void init_game(GameState* s) { memset(s, 0, sizeof(GameState)); s->turn = WHITE; s->w_king_castle=s->w_queen_castle=s->b_king_castle=s->b_queen_castle=true; s->en_passant_col=-1; for(int c=0;c<8;c++) { s->board[1][c]=(Piece){PAWN,BLACK}; s->board[6][c]=(Piece){PAWN,WHITE}; } PieceType row[] = {ROOK,KNIGHT,BISHOP,QUEEN,KING,BISHOP,KNIGHT,ROOK}; for(int c=0;c<8;c++) { s->board[0][c]=(Piece){row[c],BLACK}; s->board[7][c]=(Piece){row[c],WHITE}; } }

int main(int argc, char* argv[]) {
    if(SDL_Init(SDL_INIT_VIDEO)<0) return 1;
    gWindow = SDL_CreateWindow("Chess C Final", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, SCREEN_WIDTH, SCREEN_HEIGHT, SDL_WINDOW_SHOWN);
    gRenderer = SDL_CreateRenderer(gWindow, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    SDL_SetRenderDrawBlendMode(gRenderer, SDL_BLENDMODE_BLEND);
    gTextures[WHITE][PAWN]=loadTexture("wp.png"); gTextures[BLACK][PAWN]=loadTexture("bp.png");
    gTextures[WHITE][KNIGHT]=loadTexture("wn.png"); gTextures[BLACK][KNIGHT]=loadTexture("bn.png");
    gTextures[WHITE][BISHOP]=loadTexture("wb.png"); gTextures[BLACK][BISHOP]=loadTexture("bb.png");
    gTextures[WHITE][ROOK]=loadTexture("wr.png"); gTextures[BLACK][ROOK]=loadTexture("br.png");
    gTextures[WHITE][QUEEN]=loadTexture("wq.png"); gTextures[BLACK][QUEEN]=loadTexture("bq.png");
    gTextures[WHITE][KING]=loadTexture("wk.png"); gTextures[BLACK][KING]=loadTexture("bk.png");
    for(int c=1; c<=2; c++) for(int t=1; t<=6; t++) if(gTextures[c][t] == NULL) { printf("Error imagenes!\n"); getchar(); return 1; }
    
    // MENÚ DE SELECCIÓN
    select_game_mode();

    GameState game; init_game(&game); generate_legal_moves(&game, legal_moves, &legal_move_count); update_analysis(&game); 
    bool quit=false; SDL_Event e; int sr=-1, sc=-1;
    
    while(!quit) {
        // --- LOGICA IA (SOLO EN MODO PVE Y TURNO NEGRO) ---
        if(current_mode == MODE_PVE && game.turn == BLACK && legal_move_count > 0) {
            draw(&game, sr, sc); // Dibujar para ver el tablero antes de que piense
            SDL_Delay(50); // Pequeña pausa natural
            
            // Pensar
            Move best = get_best_move(&game);
            make_move(&game, best);
            game.turn = WHITE;
            
            // Si la IA promociona, por defecto elige Dama (Simplificación para IA)
            if(best.special >= MV_PROMOTE_Q) game.board[best.r2][best.c2].type = QUEEN;

            update_analysis(&game);
            generate_legal_moves(&game, legal_moves, &legal_move_count);
            if(legal_move_count == 0) {
                draw(&game, -1, -1);
                SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_INFORMATION, "Fin", is_in_check(&game, game.turn)?"¡Perdiste!":"Tablas", gWindow);
            }
            continue; // Saltar input humano
        }

        // --- INPUT HUMANO ---
        while(SDL_PollEvent(&e)) {
            if(e.type==SDL_QUIT) quit=true;
            
            // Bloquear input humano si es turno de la IA
            if(current_mode == MODE_PVE && game.turn == BLACK) continue;

            int mx, my; SDL_GetMouseState(&mx, &my); if(mx > BOARD_SIZE) continue; 
            int cr=my/TILE_SIZE, cc=mx/TILE_SIZE;
            
            // Clic Derecho (Mapa)
            if(e.button.button == SDL_BUTTON_RIGHT) {
                if(e.type == SDL_MOUSEBUTTONDOWN) { is_right_dragging=true; drag_start=(Square){cr,cc}; drag_current=(Square){cr,cc}; }
                else if(e.type == SDL_MOUSEBUTTONUP && is_right_dragging) { is_right_dragging=false; if(drag_start.r==cr && drag_start.c==cc) toggle_mark(cr,cc); else add_arrow(drag_start.r, drag_start.c, cr, cc); }
            } else if(e.type == SDL_MOUSEMOTION && is_right_dragging) { drag_current=(Square){cr,cc}; }
            
            // Clic Izquierdo (Mover)
            else if(e.button.button == SDL_BUTTON_LEFT && e.type == SDL_MOUSEBUTTONDOWN) {
                clear_map();
                if(sr!=-1) {
                    bool moved = false;
                    MoveType promo_choice = MV_NORMAL;
                    bool is_promotion_dest = false;
                    for(int i=0; i<legal_move_count; i++) {
                        if(legal_moves[i].r1==sr && legal_moves[i].c1==sc && legal_moves[i].r2==cr && legal_moves[i].c2==cc) {
                            if(legal_moves[i].special >= MV_PROMOTE_Q) { is_promotion_dest = true; break; }
                        }
                    }
                    if(is_promotion_dest) promo_choice = get_promotion_choice(game.turn);

                    for(int i=0; i<legal_move_count; i++) {
                        Move m = legal_moves[i];
                        if(m.r1==sr && m.c1==sc && m.r2==cr && m.c2==cc) {
                            if(promo_choice == MV_NORMAL || m.special == promo_choice) {
                                make_move(&game, m); 
                                game.turn = (game.turn==WHITE)?BLACK:WHITE;
                                update_analysis(&game); generate_legal_moves(&game, legal_moves, &legal_move_count);
                                
                                if(legal_move_count == 0) SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_INFORMATION, "Fin", is_in_check(&game, game.turn)?"Fin del Juego":"Tablas", gWindow);
                                sr=-1; sc=-1; moved=true; break;
                            }
                        }
                    }
                    if(!moved) { sr=-1; sc=-1; } if(!moved && game.board[cr][cc].color == game.turn && game.board[cr][cc].type != EMPTY) { sr=cr; sc=cc; }
                } else { if(game.board[cr][cc].color == game.turn && game.board[cr][cc].type != EMPTY) { sr=cr; sc=cc; } }
            }
        }
        draw(&game, sr, sc);
    }
    SDL_Quit(); return 0;
}