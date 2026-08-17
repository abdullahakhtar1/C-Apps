#include "raylib.h"
#include <stdio.h>
#include <string.h>

#define BOARD_SIZE 800
#define SQ 100
#define MAX_HISTORY 512

/*
    ADVANCED RAYLIB CHESS
    Lessons 11-20 combined:

    11  Pawn promotion
    12  Castling
    13  En-passant
    14  Check / checkmate
    15  Stalemate
    16  Undo
    17  Move history
    18  Save / load
    19  Restart
    20  Clean advanced game structure

    Required folders:
        assets/pieces/white_king.png
        assets/pieces/white_queen.png
        assets/pieces/white_rook.png
        assets/pieces/white_bishop.png
        assets/pieces/white_knight.png
        assets/pieces/white_pawn.png
        assets/pieces/black_king.png
        assets/pieces/black_queen.png
        assets/pieces/black_rook.png
        assets/pieces/black_bishop.png
        assets/pieces/black_knight.png
        assets/pieces/black_pawn.png
*/

typedef struct {
    char b[8][8];
    bool whiteTurn;

    bool wKingMoved, bKingMoved;
    bool wRookAMoved, wRookHMoved;
    bool bRookAMoved, bRookHMoved;

    int epRow, epCol;          // en-passant target square, -1 if none
} Position;

typedef struct {
    Position pos;
    char movedPiece;
    char capturedPiece;
    int fr, fc, tr, tc;
} History;

Texture2D texWK, texWQ, texWR, texWB, texWN, texWP;
Texture2D texBK, texBQ, texBR, texBB, texBN, texBP;

History history[MAX_HISTORY];
int historyCount = 0;

static Texture2D pieceTexture(char p) {
    switch (p) {
        case 'K': return texWK; case 'Q': return texWQ;
        case 'R': return texWR; case 'B': return texWB;
        case 'N': return texWN; case 'P': return texWP;
        case 'k': return texBK; case 'q': return texBQ;
        case 'r': return texBR; case 'b': return texBB;
        case 'n': return texBN; case 'p': return texBP;
    }
    return texWP;
}

static bool whitePiece(char p) {
    return p=='K'||p=='Q'||p=='R'||p=='B'||p=='N'||p=='P';
}
static bool blackPiece(char p) {
    return p=='k'||p=='q'||p=='r'||p=='b'||p=='n'||p=='p';
}
static bool inside(int r,int c) {
    return r>=0 && r<8 && c>=0 && c<8;
}

static void initPosition(Position *p) {
    const char *rows[8] = {
        "rnbqkbnr","pppppppp","        ","        ",
        "        ","        ","PPPPPPPP","RNBQKBNR"
    };
    for (int r=0;r<8;r++)
        for (int c=0;c<8;c++)
            p->b[r][c]=rows[r][c];

    p->whiteTurn=true;
    p->wKingMoved=p->bKingMoved=false;
    p->wRookAMoved=p->wRookHMoved=false;
    p->bRookAMoved=p->bRookHMoved=false;
    p->epRow=p->epCol=-1;
}

static bool sameSide(char a,char b) {
    return (whitePiece(a)&&whitePiece(b)) ||
           (blackPiece(a)&&blackPiece(b));
}

static bool pathClear(const Position *p,int fr,int fc,int tr,int tc) {
    int dr=(tr>fr)-(tr<fr);
    int dc=(tc>fc)-(tc<fc);
    int r=fr+dr,c=fc+dc;
    while(r!=tr || c!=tc) {
        if(p->b[r][c]!=' ') return false;
        r+=dr;c+=dc;
    }
    return true;
}

static bool pseudoMove(const Position *p,int fr,int fc,int tr,int tc) {
    if(!inside(fr,fc)||!inside(tr,tc)) return false;
    char pc=p->b[fr][fc], dst=p->b[tr][tc];
    if(pc==' ' || sameSide(pc,dst)) return false;

    int dr=tr-fr, dc=tc-fc;
    int adr=dr<0?-dr:dr, adc=dc<0?-dc:dc;

    if(pc=='P') {
        if(dc==0 && dst==' ' && dr==-1) return true;
        if(dc==0 && dst==' ' && fr==6 && dr==-2 &&
           p->b[5][fc]==' ') return true;
        if(adr==1 && dr==-1 && blackPiece(dst)) return true;
        return false;
    }
    if(pc=='p') {
        if(dc==0 && dst==' ' && dr==1) return true;
        if(dc==0 && dst==' ' && fr==1 && dr==2 &&
           p->b[2][fc]==' ') return true;
        if(adr==1 && dr==1 && whitePiece(dst)) return true;
        return false;
    }
    if(pc=='N'||pc=='n')
        return (adr==2&&adc==1)||(adr==1&&adc==2);
    if(pc=='B'||pc=='b')
        return adr==adc && pathClear(p,fr,fc,tr,tc);
    if(pc=='R'||pc=='r')
        return (dr==0||dc==0) && pathClear(p,fr,fc,tr,tc);
    if(pc=='Q'||pc=='q')
        return ((adr==adc)||(dr==0)||(dc==0)) &&
               pathClear(p,fr,fc,tr,tc);
    if(pc=='K'||pc=='k')
        return adr<=1 && adc<=1;

    return false;
}

static bool findKing(const Position *p,bool white,int *kr,int *kc) {
    char k=white?'K':'k';
    for(int r=0;r<8;r++) for(int c=0;c<8;c++)
        if(p->b[r][c]==k){*kr=r;*kc=c;return true;}
    return false;
}

/* Attack test deliberately does NOT call normal pawn movement,
   because pawn attacks differ from pawn forward movement. */
static bool attacked(const Position *p,int tr,int tc,bool byWhite) {
    for(int r=0;r<8;r++) for(int c=0;c<8;c++) {
        char pc=p->b[r][c];
        if(pc==' ') continue;
        if(byWhite && !whitePiece(pc)) continue;
        if(!byWhite && !blackPiece(pc)) continue;

        int dr=tr-r, dc=tc-c;
        int adr=dr<0?-dr:dr, adc=dc<0?-dc:dc;

        if(pc=='P' && dr==-1 && adc==1) return true;
        if(pc=='p' && dr==1 && adc==1) return true;
        if((pc=='N'||pc=='n') &&
           ((adr==2&&adc==1)||(adr==1&&adc==2))) return true;
        if((pc=='B'||pc=='b') && adr==adc &&
           pathClear(p,r,c,tr,tc)) return true;
        if((pc=='R'||pc=='r') && (dr==0||dc==0) &&
           pathClear(p,r,c,tr,tc)) return true;
        if((pc=='Q'||pc=='q') &&
           ((adr==adc)||(dr==0)||(dc==0)) &&
           pathClear(p,r,c,tr,tc)) return true;
        if((pc=='K'||pc=='k') && adr<=1 && adc<=1) return true;
    }
    return false;
}

static bool inCheck(const Position *p,bool white) {
    int r,c;
    if(!findKing(p,white,&r,&c)) return true;
    return attacked(p,r,c,!white);
}

/* Apply a move to a copy. Handles castling and en-passant.
   Promotion is performed by the caller after choosing a piece. */
static bool applyMove(Position *p,int fr,int fc,int tr,int tc) {
    char pc=p->b[fr][fc];
    if(pc==' ') return false;

    /* en-passant capture */
    if((pc=='P'||pc=='p') && fc!=tc && p->b[tr][tc]==' ' &&
       tr==p->epRow && tc==p->epCol) {
        int capRow = (pc=='P') ? tr+1 : tr-1;
        p->b[capRow][tc]=' ';
    }

    /* castling */
    if((pc=='K'||pc=='k') && fr==tr && (tc-fc==2 || tc-fc==-2)) {
        if(tc==6) {
            p->b[tr][5]=p->b[tr][7];
            p->b[tr][7]=' ';
        } else {
            p->b[tr][3]=p->b[tr][0];
            p->b[tr][0]=' ';
        }
    }

    p->b[tr][tc]=pc;
    p->b[fr][fc]=' ';

    p->epRow=p->epCol=-1;
    if(pc=='P' && fr==6 && tr==4) {
        p->epRow=5; p->epCol=fc;
    }
    if(pc=='p' && fr==1 && tr==3) {
        p->epRow=2; p->epCol=fc;
    }

    if(pc=='K') p->wKingMoved=true;
    if(pc=='k') p->bKingMoved=true;
    if(pc=='R' && fr==7 && fc==0) p->wRookAMoved=true;
    if(pc=='R' && fr==7 && fc==7) p->wRookHMoved=true;
    if(pc=='r' && fr==0 && fc==0) p->bRookAMoved=true;
    if(pc=='r' && fr==0 && fc==7) p->bRookHMoved=true;

    /* Capturing a rook on its original square makes castling unavailable. */
    if(tr==7 && tc==0 && p->b[tr][tc]=='R') p->wRookAMoved=true;
    if(tr==7 && tc==7 && p->b[tr][tc]=='R') p->wRookHMoved=true;
    if(tr==0 && tc==0 && p->b[tr][tc]=='r') p->bRookAMoved=true;
    if(tr==0 && tc==7 && p->b[tr][tc]=='r') p->bRookHMoved=true;

    p->whiteTurn=!p->whiteTurn;
    return true;
}

static bool castleLegal(const Position *p,int fr,int fc,int tr,int tc) {
    char pc=p->b[fr][fc];
    bool white=(pc=='K');
    if(!((pc=='K'&&white)||pc=='k')) return false;
    if(fr!=tr || (tc!=6 && tc!=2)) return false;

    if(white) {
        if(p->wKingMoved || fr!=7 || fc!=4) return false;
        if(tc==6) {
            if(p->wRookHMoved || p->b[7][7]!='R') return false;
            if(p->b[7][5]!=' '||p->b[7][6]!=' ') return false;
            if(attacked(p,7,4,false)||attacked(p,7,5,false)||attacked(p,7,6,false)) return false;
        } else {
            if(p->wRookAMoved || p->b[7][0]!='R') return false;
            if(p->b[7][1]!=' '||p->b[7][2]!=' '||p->b[7][3]!=' ') return false;
            if(attacked(p,7,4,false)||attacked(p,7,3,false)||attacked(p,7,2,false)) return false;
        }
        return true;
    } else {
        if(p->bKingMoved || fr!=0 || fc!=4) return false;
        if(tc==6) {
            if(p->bRookHMoved || p->b[0][7]!='r') return false;
            if(p->b[0][5]!=' '||p->b[0][6]!=' ') return false;
            if(attacked(p,0,4,true)||attacked(p,0,5,true)||attacked(p,0,6,true)) return false;
        } else {
            if(p->bRookAMoved || p->b[0][0]!='r') return false;
            if(p->b[0][1]!=' '||p->b[0][2]!=' '||p->b[0][3]!=' ') return false;
            if(attacked(p,0,4,true)||attacked(p,0,3,true)||attacked(p,0,2,true)) return false;
        }
        return true;
    }
}

static bool legalMove(const Position *p,int fr,int fc,int tr,int tc) {
    char pc=p->b[fr][fc];
    if(pc==' ') return false;

    bool white=whitePiece(pc);
    if(white != p->whiteTurn) return false;

    if((pc=='K'||pc=='k') && fr==tr && (tc-fc==2 || tc-fc==-2))
        return castleLegal(p,fr,fc,tr,tc);

    if(!pseudoMove(p,fr,fc,tr,tc)) {
        /* allow en-passant */
        if(!((pc=='P'||pc=='p') && fc!=tc &&
             p->b[tr][tc]==' ' && tr==p->epRow && tc==p->epCol))
            return false;
    }

    Position q=*p;
    if(!applyMove(&q,fr,fc,tr,tc)) return false;
    return !inCheck(&q,white);
}

static bool hasLegalMove(const Position *p,bool white) {
    Position q=*p;
    q.whiteTurn=white;
    for(int fr=0;fr<8;fr++) for(int fc=0;fc<8;fc++) {
        char pc=q.b[fr][fc];
        if(pc==' ' || whitePiece(pc)!=white) continue;
        for(int tr=0;tr<8;tr++) for(int tc=0;tc<8;tc++)
            if(legalMove(&q,fr,fc,tr,tc)) return true;
    }
    return false;
}

static void pushHistory(const Position *p,char moved,char captured,int fr,int fc,int tr,int tc) {
    if(historyCount<MAX_HISTORY) {
        history[historyCount].pos=*p;
        history[historyCount].movedPiece=moved;
        history[historyCount].capturedPiece=captured;
        history[historyCount].fr=fr;
        history[historyCount].fc=fc;
        history[historyCount].tr=tr;
        history[historyCount].tc=tc;
        historyCount++;
    }
}

static void drawBoard(const Position *p,int sr,int sc) {
    for(int r=0;r<8;r++) for(int c=0;c<8;c++) {
        int x=c*SQ,y=r*SQ;
        Color square=((r+c)%2==0)?(Color){240,217,181,255}:(Color){181,136,99,255};
        DrawRectangle(x,y,SQ,SQ,square);

        if(r==sr && c==sc)
            DrawRectangle(x,y,SQ,SQ,(Color){246,246,105,150});

        if(sr>=0 && legalMove(p,sr,sc,r,c)) {
            DrawCircle(x+50,y+50,10,(Color){40,180,70,220});
        }

        if(p->b[r][c]!=' ') {
            Texture2D t=pieceTexture(p->b[r][c]);
            DrawTexturePro(t,
                (Rectangle){0,0,(float)t.width,(float)t.height},
                (Rectangle){(float)x,(float)y,(float)SQ,(float)SQ},
                (Vector2){0,0},0,WHITE);
        }
    }
}

static void drawPromotion(bool white) {
    DrawRectangle(130,260,540,280,(Color){25,25,25,245});
    DrawText("CHOOSE PROMOTION",245,285,30,WHITE);
    const char *names[4]={"QUEEN","ROOK","BISHOP","KNIGHT"};
    char pieces[4]= { white?'Q':'q', white?'R':'r', white?'B':'b', white?'N':'n' };

    for(int i=0;i<4;i++) {
        int x=155+i*125;
        DrawRectangle(x,340,110,120,LIGHTGRAY);
        Texture2D t=pieceTexture(pieces[i]);
        DrawTexturePro(t,(Rectangle){0,0,(float)t.width,(float)t.height},
                       (Rectangle){(float)x+15,345,80,80},
                       (Vector2){0,0},0,WHITE);
        DrawText(names[i],x+5,435,15,BLACK);
    }
}

static bool saveGame(const Position *p) {
    FILE *f=fopen("chess_save.dat","wb");
    if(!f) return false;
    fwrite(p,sizeof(Position),1,f);
    fclose(f);
    return true;
}

static bool loadGame(Position *p) {
    FILE *f=fopen("chess_save.dat","rb");
    if(!f) return false;
    bool ok=fread(p,sizeof(Position),1,f)==1;
    fclose(f);
    return ok;
}

int main(void) {
    InitWindow(BOARD_SIZE,BOARD_SIZE,"Advanced C Raylib Chess");
    SetTargetFPS(60);

    texWK=LoadTexture("assets/pieces/white_king.png");
    texWQ=LoadTexture("assets/pieces/white_queen.png");
    texWR=LoadTexture("assets/pieces/white_rook.png");
    texWB=LoadTexture("assets/pieces/white_bishop.png");
    texWN=LoadTexture("assets/pieces/white_knight.png");
    texWP=LoadTexture("assets/pieces/white_pawn.png");

    texBK=LoadTexture("assets/pieces/black_king.png");
    texBQ=LoadTexture("assets/pieces/black_queen.png");
    texBR=LoadTexture("assets/pieces/black_rook.png");
    texBB=LoadTexture("assets/pieces/black_bishop.png");
    texBN=LoadTexture("assets/pieces/black_knight.png");
    texBP=LoadTexture("assets/pieces/black_pawn.png");

    Position pos;
    initPosition(&pos);

    int sr=-1,sc=-1;
    bool promotion=false;
    int proRow=-1,proCol=-1;
    bool proWhite=false;

    bool gameOver=false;
    bool checkmate=false;
    bool stalemate=false;
    bool saved=false;

    while(!WindowShouldClose()) {
        /* R = restart */
        if(IsKeyPressed(KEY_R)) {
            initPosition(&pos);
            historyCount=0;
            sr=sc=-1;
            promotion=false;
            gameOver=checkmate=stalemate=false;
            saved=false;
        }

        /* Ctrl+Z = undo */
        if(IsKeyDown(KEY_LEFT_CONTROL) && IsKeyPressed(KEY_Z) &&
           historyCount>0 && !promotion) {
            historyCount--;
            pos=history[historyCount].pos;
            sr=sc=-1;
            gameOver=checkmate=stalemate=false;
        }

        /* Ctrl+S = save */
        if(IsKeyDown(KEY_LEFT_CONTROL) && IsKeyPressed(KEY_S) && !promotion)
            saved=saveGame(&pos);

        /* Ctrl+L = load */
        if(IsKeyDown(KEY_LEFT_CONTROL) && IsKeyPressed(KEY_L)) {
            if(loadGame(&pos)) {
                historyCount=0;
                sr=sc=-1;
                promotion=false;
                gameOver=checkmate=stalemate=false;
                saved=true;
            }
        }

        if(!gameOver && !promotion && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
            Vector2 m=GetMousePosition();
            int c=(int)(m.x/SQ),r=(int)(m.y/SQ);

            if(inside(r,c)) {
                if(sr==-1) {
                    char pc=pos.b[r][c];
                    if(pc!=' ' && whitePiece(pc)==pos.whiteTurn) {
                        sr=r;sc=c;
                    }
                } else {
                    if(legalMove(&pos,sr,sc,r,c)) {
                        char moved=pos.b[sr][sc];
                        char captured=pos.b[r][c];

                        pushHistory(&pos,moved,captured,sr,sc,r,c);
                        applyMove(&pos,sr,sc,r,c);

                        /* promotion */
                        if((moved=='P' && r==0)||(moved=='p' && r==7)) {
                            promotion=true;
                            proRow=r;proCol=c;
                            proWhite=(moved=='P');
                        } else {
                            bool side=pos.whiteTurn;
                            if(!hasLegalMove(&pos,side)) {
                                gameOver=true;
                                if(inCheck(&pos,side)) checkmate=true;
                                else stalemate=true;
                            }
                        }
                    }
                    sr=sc=-1;
                }
            }
        }

        /* Promotion buttons */
        if(promotion && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
            Vector2 m=GetMousePosition();
            if(m.y>=340 && m.y<=460 && m.x>=155 && m.x<655) {
                int i=(int)((m.x-155)/125);
                if(i>3)i=3;
                char np;
                if(proWhite) {
                    char a[4]={'Q','R','B','N'}; np=a[i];
                } else {
                    char a[4]={'q','r','b','n'}; np=a[i];
                }
                pos.b[proRow][proCol]=np;
                promotion=false;

                bool side=pos.whiteTurn;
                if(!hasLegalMove(&pos,side)) {
                    gameOver=true;
                    if(inCheck(&pos,side)) checkmate=true;
                    else stalemate=true;
                }
            }
        }

        BeginDrawing();
        ClearBackground(RAYWHITE);

        drawBoard(&pos,sr,sc);

        if(!gameOver && !promotion) {
            DrawRectangle(0,0,250,42,(Color){255,255,255,220});
            DrawText(pos.whiteTurn?"WHITE TURN":"BLACK TURN",10,10,20,BLACK);

            if(inCheck(&pos,pos.whiteTurn))
                DrawText("CHECK!",130,10,20,RED);
        }

        if(promotion)
            drawPromotion(proWhite);

        if(gameOver) {
            DrawRectangle(120,280,560,220,(Color){20,20,20,240});

            if(checkmate) {
                DrawText("CHECKMATE!",260,320,48,RED);
                DrawText(pos.whiteTurn?"BLACK WINS!":"WHITE WINS!",270,390,32,WHITE);
            } else {
                DrawText("STALEMATE!",270,320,48,YELLOW);
                DrawText("DRAW",370,390,32,WHITE);
            }

            DrawText("Press R to restart",290,445,20,WHITE);
        }

        /* Controls */
        DrawRectangle(0,760,800,40,(Color){245,245,245,230});
        DrawText("Ctrl+Z Undo   Ctrl+S Save   Ctrl+L Load   R Restart",
                 155,770,16,DARKGRAY);

        if(saved)
            DrawText("Saved",700,10,18,GREEN);

        EndDrawing();
    }

    UnloadTexture(texWK); UnloadTexture(texWQ); UnloadTexture(texWR);
    UnloadTexture(texWB); UnloadTexture(texWN); UnloadTexture(texWP);
    UnloadTexture(texBK); UnloadTexture(texBQ); UnloadTexture(texBR);
    UnloadTexture(texBB); UnloadTexture(texBN); UnloadTexture(texBP);

    CloseWindow();
    return 0;
}
