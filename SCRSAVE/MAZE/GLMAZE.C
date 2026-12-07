#include "pch.c"
#pragma hdrstop

#include <time.h>
#include <stdio.h>
#include <string.h>
#include "mazedlg.h"
#include <assert.h>

MazeView vw;
MazeSolution sol;

MazeOptions maze_options =
{
    FALSE,          // depth_test
    RENDER_FLAT,    // render mode (WALLS)
    RENDER_FLAT,    // render mode (FLOOR)
    RENDER_FLAT,    // render mode (CEILING)
    FALSE,           // frame_count
    FALSE,          // top_view
    TRUE,           // eye_view
    FALSE,          // single_step
    FALSE,          // all_alpha
    FALSE,          // bDither
    1               // nrats
};

float gfAspect = 1.0f;  // aspect ratio

#define SST_NEW_MAZE    0
#define SST_MAZE_GROW   1
#define SST_SOLVING     2
#define SST_MAZE_SHRINK 3
#define SST_ROTATE      4

int solve_state = SST_NEW_MAZE;

// Table of textures used.  The first entries contain 1 texture for each main
// surface, followed by textures used for various objects
TEXTURE all_textures[NUM_TEXTURES];

// Environment associated with the texture (repetition, palette rotation,..) 
// For now, have one for each of the textures in all_textures.  But, this 
// could be a per-object thing.
TEX_ENV gTexEnv[NUM_TEXTURES];

// texture environment mode
int gTexEnvMode;

// Texture resources for the main surfaces
TEX_RES gTexResSurf[NUM_DEF_SURFACE_TEXTURES] = {
    {TEX_BMP, IDB_BRICK},       // default textures
    {TEX_BMP, IDB_WOOD},
    {TEX_BMP, IDB_CASTLE},
    {TEX_A8,  IDB_CURL4},       // mandelbrot textures
    {TEX_A8,  IDB_BHOLE4},
    {TEX_A8,  IDB_SNOWFLAK},
    {TEX_A8,  IDB_SWIRLX4}
};
    
// Texture resources for objects
TEX_RES gTexResObject[NUM_OBJECT_TEXTURES] = {
    {TEX_A8,  IDB_START},
    {TEX_A8,  IDB_END},
    {TEX_A8,  IDB_RAT},
    {TEX_A8,  IDB_AD},
    {TEX_BMP, IDB_COVER}
};
SSContext gssc;

void maze_Init( void *data );
void RotateTexturePalettes( TEX_ENV *pTexEnv, int count, int iRot );

enum {
    TIMER_START = 0,
    TIMER_STOP
};

extern BOOL gbMazeDepth;

void Draw(void)
{
    /* v1.0.2: always clear.  The original skipped the clear when floor,
       ceiling and walls were all drawn, relying on them to cover every
       pixel.  On a wide view the edges were not covered (walls outside the
       old 90-degree cone were never drawn), so stale back-buffer pixels
       smeared there as ghosting/trails.  A full clear costs nothing. */
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | (gbMazeDepth ? GL_DEPTH_BUFFER_BIT : 0));

    if (maze_options.eye_view)
    {
        DrawMaze(&vw);
    }

    if (maze_options.top_view)
    {
        DrawTopView(&vw);
    }
    
    glFlush();
}

MazeGoal maze_goals[MAX_GOALS];
int ngoals;

Object special_obj[MAX_SPECIALS];

#define MAX_LETTERS 3
Object letters_obj[MAX_LETTERS];

typedef struct _Rat
{
    Object obj;
    MazeView vw;
    MazeSolution sol;
} Rat;
Rat rats[MAX_RATS];

void NewMazeList(void)
{
    glNewList(maze_walls_list, GL_COMPILE);
    DrawMazeWalls();
    glEndList();
}

void UpdateRatPosition(Rat *rat)
{
    MoveObject(&rat->obj, rat->vw.pos.x, rat->vw.pos.y);
    // Invert the angle because view angles move opposite to
    // object angles
    rat->obj.ang = FaAdd(0, -rat->vw.ang);
}

// Simple routines to pick cells at random while guaranteeing
// that those cells are unoccupied

static int rnd_cells[MAZE_CELLS];
static int nrnd_cells;

void InitRandomCells(void)
{
    int i;

    nrnd_cells = MAZE_CELLS;
    for (i = 0; i < nrnd_cells; i++)
    {
        rnd_cells[i] = i;
    }
}

void PickRandomCell(IntPt2 *pos)
{
    int idx, t;

#if DBG
    if (nrnd_cells == 0)
    {
        MessageBox(GetDesktopWindow(), TEXT("Out of random cells"),
                   NULL, MB_OK);
        pos->x = 0;
        pos->y = 0;
        return;
    }
#endif
    
    idx = rand() % nrnd_cells;
    nrnd_cells--;
    t = rnd_cells[idx];
    rnd_cells[idx] = rnd_cells[nrnd_cells];
    pos->x = t % MAZE_GRID;
    pos->y = t / MAZE_GRID;
}

void RemoveRandomCell(IntPt2 *pos)
{
    int i, idx;

    for (i = 0; i < nrnd_cells; i++)
    {
        idx = rnd_cells[i];
        if ((idx % MAZE_GRID) == pos->x &&
            (idx / MAZE_GRID) == pos->y)
        {
            nrnd_cells--;
            rnd_cells[i] = rnd_cells[nrnd_cells];
            return;
        }
    }
}

static BOOL gInterpSnap;

void NewMaze(void)
{
    IntPt2 cell, start_cell;
    int i, nspecials, nads;
    static BOOL firstMaze = TRUE;

    // If not in full screen mode, move the maze window around after it's solved
    if( !gbTurboMode && !firstMaze )
        ss_RandomWindowPos();

    InitRandomCells();
    
    if (!InitMaze(&start_cell, maze_goals, &ngoals))
    {
        printf("InitMaze failed\n");
        exit(1);
    }

    RemoveRandomCell(&start_cell);
    cell.x = maze_goals[GOAL_END].clx;
    cell.y = maze_goals[GOAL_END].cly;
    RemoveRandomCell(&cell);

    nspecials = rand() % MAX_SPECIALS;
    for (i = 0; i < nspecials; i++)
    {
        PickRandomCell(&cell);
        maze_goals[ngoals].clx = cell.x;
        maze_goals[ngoals].cly = cell.y;
        maze_goals[ngoals].user = &special_obj[i];
        
        special_obj[i].w = FMAZE_CELL_SIZE/4;
        special_obj[i].h = FxFltVal(.25);
        special_obj[i].z = special_obj[i].h;
        special_obj[i].col = 15;
        special_obj[i].draw_style = DRAW_SPECIAL;
        special_obj[i].draw_arg = rand() % SPECIAL_ARG_COUNT;
        special_obj[i].ang = FaDeg(0);
        special_obj[i].user1 = (rand() % 6)+2;
        special_obj[i].user2 = rand() % 5;
        special_obj[i].user3 = 0;
        PlaceObject(&special_obj[i],
                    CellToMfx(maze_goals[ngoals].clx)+FMAZE_CELL_SIZE/2,
                    CellToMfx(maze_goals[ngoals].cly)+FMAZE_CELL_SIZE/2);
        ngoals++;
    }
    while (i < MAX_SPECIALS)
    {
        special_obj[i].cell = NULL;
        i++;
    }

    nads = (rand() % (MAX_LETTERS*2))-MAX_LETTERS+1;
    for (i = 0; i < nads; i++)
    {
        PickRandomCell(&cell);
        
        letters_obj[i].w = FMAZE_CELL_SIZE/3;
        letters_obj[i].h = FxFltVal(.33);
        letters_obj[i].z = FxFltVal(.5);
        letters_obj[i].col = 15;
        letters_obj[i].draw_style = DRAW_POLYGON;
        letters_obj[i].pTexEnv = &gTexEnv[ TEX_AD ];
        letters_obj[i].ang = FaDeg(0);
        PlaceObject(&letters_obj[i],
                    CellToMfx(cell.x)+FMAZE_CELL_SIZE/2,
                    CellToMfx(cell.y)+FMAZE_CELL_SIZE/2);
    }
    while (i < MAX_LETTERS)
    {
        letters_obj[i].cell = NULL;
        i++;
    }

    for (i = 0; i < maze_options.nrats; i++)
    {
        PickRandomCell(&cell);
        
        rats[i].obj.w = FMAZE_CELL_SIZE/4;
        rats[i].obj.h = FxFltVal(.125);
        rats[i].obj.z = rats[i].obj.h;
        rats[i].obj.col = 16;
        rats[i].obj.draw_style = DRAW_POLYGON;
        rats[i].obj.pTexEnv = &gTexEnv[ TEX_RAT ];
        SolveMazeStart(&rats[i].vw, &maze_cells[0][0], MAZE_GRID, MAZE_GRID,
                       &cell, SOL_DIR_LEFT,
                       NULL, 0,
                       (rand() % 1000) > 500 ? SOL_TURN_LEFT : SOL_TURN_RIGHT,
                       &rats[i].sol);
        // Need to force this to NULL when a new maze is generated so
        // that moving doesn't try to use old maze data
        rats[i].obj.cell = NULL;
        UpdateRatPosition(&rats[i]);
    }
    
    NewMazeList();
    
    SolveMazeStart(&vw, &maze_cells[0][0], MAZE_GRID, MAZE_GRID,
                   &start_cell, SOL_DIR_RIGHT,
                   maze_goals, ngoals,
                   (rand() % 1000) > 500 ? SOL_TURN_LEFT : SOL_TURN_RIGHT,
                   &sol);

    solve_state = SST_MAZE_GROW;
    firstMaze = FALSE;
    gInterpSnap = TRUE;  /* do not interpolate across a maze reset */
}

static MazeGoal *found_goal = NULL;
static int rot_step;

/* Classic 3D Maze on mid-90s hardware ran at roughly 20–22 frames (and
   therefore logic steps) per second.  A cell traversal and a 90° turn
   each take ARC_STEPS (18) logic ticks in slvmaze.c, so 22 Hz gives
   ~0.82 s per cell and per quarter-turn — the original NT 4 timing,
   not the 60 Hz “fast motion” of an uncapped modern loop.

   Logic stays at this fixed rate.  Draw() still runs every display
   frame (up to 240 Hz) with the previous and current states linearly
   interpolated so motion stays smooth. */
#define MAZE_LOGIC_HZ     22.0
#define MAZE_LOGIC_DT     (1.0 / MAZE_LOGIC_HZ)

typedef struct {
    FxValue x, y;
    FaAngle ang;
} ViewSnap;

typedef struct {
    ViewSnap cam;
    double   view_rot;
    float    maze_height;
    ViewSnap rats[MAX_RATS];
    FaAngle  special_ang[MAX_SPECIALS];
    float    special_user3[MAX_SPECIALS];
    BOOL     valid;
} RenderSnap;

static RenderSnap gPrevSnap, gCurrSnap;

static float LerpF(float a, float b, float t)
{
    return a + (b - a) * t;
}

/* Shortest-path lerp in degrees, wrapping across 0/360. */
static double LerpDeg(double a, double b, float t)
{
    double d = b - a;
    while( d > 180.0 )  d -= 360.0;
    while( d < -180.0 ) d += 360.0;
    return a + d * (double)t;
}

/* FaAngle is radians under FX_SINGLE; wrap across the +/- PI boundary
   and also across the 360-entry LUT if built with integer angles. */
static FaAngle LerpFa(FaAngle a, FaAngle b, float t)
{
    double da = FaFltDegVal(b) - FaFltDegVal(a);
    while( da > 180.0 )  da -= 360.0;
    while( da < -180.0 ) da += 360.0;
    return (FaAngle)FaDeg( FaFltDegVal(a) + da * (double)t );
}

static void CaptureRenderSnap(RenderSnap *s)
{
    int i;

    s->cam.x = vw.pos.x;
    s->cam.y = vw.pos.y;
    s->cam.ang = vw.ang;
    s->view_rot = view_rot;
    s->maze_height = maze_height;
    for( i = 0; i < MAX_RATS; i++ )
    {
        s->rats[i].x = rats[i].obj.p.x;
        s->rats[i].y = rats[i].obj.p.y;
        s->rats[i].ang = rats[i].obj.ang;
    }
    for( i = 0; i < MAX_SPECIALS; i++ )
    {
        s->special_ang[i] = special_obj[i].ang;
        s->special_user3[i] = special_obj[i].user3;
    }
    s->valid = TRUE;
}

static void ApplyRenderSnap(const RenderSnap *s)
{
    int i;

    vw.pos.x = s->cam.x;
    vw.pos.y = s->cam.y;
    vw.ang = s->cam.ang;
    view_rot = s->view_rot;
    maze_height = s->maze_height;
    for( i = 0; i < MAX_RATS; i++ )
    {
        rats[i].obj.p.x = s->rats[i].x;
        rats[i].obj.p.y = s->rats[i].y;
        rats[i].obj.ang = s->rats[i].ang;
    }
    for( i = 0; i < MAX_SPECIALS; i++ )
    {
        special_obj[i].ang = s->special_ang[i];
        special_obj[i].user3 = s->special_user3[i];
    }
}

static void ApplyLerpedSnap(const RenderSnap *a, const RenderSnap *b, float t)
{
    int i;

    if( t < 0.0f ) t = 0.0f;
    if( t > 1.0f ) t = 1.0f;
    if( !a->valid || t <= 0.0f )
    {
        ApplyRenderSnap(a->valid ? a : b);
        return;
    }
    if( t >= 1.0f )
    {
        ApplyRenderSnap(b);
        return;
    }

    vw.pos.x = (FxValue)LerpF((float)a->cam.x, (float)b->cam.x, t);
    vw.pos.y = (FxValue)LerpF((float)a->cam.y, (float)b->cam.y, t);
    vw.ang = LerpFa(a->cam.ang, b->cam.ang, t);
    view_rot = LerpDeg(a->view_rot, b->view_rot, t);
    maze_height = LerpF(a->maze_height, b->maze_height, t);
    for( i = 0; i < MAX_RATS; i++ )
    {
        rats[i].obj.p.x = (FxValue)LerpF((float)a->rats[i].x, (float)b->rats[i].x, t);
        rats[i].obj.p.y = (FxValue)LerpF((float)a->rats[i].y, (float)b->rats[i].y, t);
        rats[i].obj.ang = LerpFa(a->rats[i].ang, b->rats[i].ang, t);
    }
    for( i = 0; i < MAX_SPECIALS; i++ )
    {
        special_obj[i].ang = LerpFa(a->special_ang[i], b->special_ang[i], t);
        special_obj[i].user3 = LerpF(a->special_user3[i], b->special_user3[i], t);
    }
}

/* Optional diagnostics: set environment variable SSMAZE_DIAG to a file
   path and the screen saver writes renderer / depth / vsync / frame-rate
   info there about 6 seconds after it starts.  Does nothing otherwise. */
static char gszDiag[MAX_PATH];
static char gszDiagHead[1024];

static void MazeDiagFrame(LARGE_INTEGER now, LARGE_INTEGER freq)
{
    static LARGE_INTEGER t0, tprev;
    static int frames = 0, done = 0;
    static double maxdt = 0.0, sumdt = 0.0;
    double dt, el;

    if( done || !gszDiag[0] )
        return;
    if( frames == 0 ) {
        t0 = tprev = now;
        frames = 1;
        return;
    }
    dt = (double)(now.QuadPart - tprev.QuadPart) / (double)freq.QuadPart;
    tprev = now;
    el = (double)(now.QuadPart - t0.QuadPart) / (double)freq.QuadPart;
    if( el > 1.0 ) {          /* skip the first second (startup) */
        static int counted = 0;
        counted++;
        sumdt += dt;
        if( dt > maxdt ) maxdt = dt;
        if( el > 6.0 ) {
            FILE *f = fopen( gszDiag, "w" );
            if( f ) {
                fputs( gszDiagHead, f );
                fprintf( f, "frames=%d avg_fps=%.1f avg_ms=%.3f max_ms=%.3f\n",
                         counted, counted / sumdt, 1000.0*sumdt/counted,
                         1000.0*maxdt );
                fclose( f );
            }
            done = 1;
        }
    }
    frames++;
}

static void LogicTick(void)
{
    int i;
    MazeGoal *goal;

    switch(solve_state)
    {
    case SST_NEW_MAZE:
        view_rot = 0;
        maze_height = 0.0f;
        NewMaze();
        break;

    case SST_SOLVING:
        for (i = 0; i < maze_options.nrats; i++)
        {
            SolveMazeStep(&rats[i].vw, &rats[i].sol);
            UpdateRatPosition(&rats[i]);
        }

        goal = SolveMazeStep(&vw, &sol);
        if (goal == &maze_goals[GOAL_END])
        {
            solve_state = SST_MAZE_SHRINK;
        }
        else if (goal != NULL)
        {
            solve_state = SST_ROTATE;
            found_goal = goal;
            rot_step = 0;
        }
        break;

    case SST_MAZE_GROW:
        maze_height += .025f;
        if (maze_height >= 1.0f)
        {
            solve_state = SST_SOLVING;
        }
        break;

    case SST_MAZE_SHRINK:
        maze_height -= .025f;
        if (maze_height <= 0.0f)
        {
            solve_state = SST_NEW_MAZE;
        }
        break;

    case SST_ROTATE:
        view_rot += 10.0;
        if (++rot_step == 18)
        {
            Object *sp_obj;

            sp_obj = (Object *)found_goal->user;
            RemoveObject(sp_obj);

            solve_state = SST_SOLVING;
            ngoals--;
            if (found_goal < maze_goals+ngoals)
            {
                memmove(found_goal, found_goal+1,
                        sizeof(MazeGoal)*(ngoals-(found_goal-maze_goals)));
            }
            SolveMazeSetGoals(&sol, maze_goals, ngoals);
            found_goal = NULL;

            if (view_rot >= 360.0)
            {
                view_rot = 0.0;
            }
            else
            {
                view_rot = 180.0;
            }
        }
        break;
    }

    for (i = 0; i < MAX_SPECIALS; i++)
    {
        /* Increment rotations of any specials still present in the maze */
        if (special_obj[i].cell != NULL)
        {
            special_obj[i].ang = FaAdd(special_obj[i].ang,
                                       FaDeg(special_obj[i].user1));
            special_obj[i].user3 += special_obj[i].user2;
        }
    }

    /* Palette animation is a discrete 8-bit rotation — pace it with the
       logic tick, not the display refresh, or psychedelic textures race. */
    RotateTexturePalettes( gTexEnv, NUM_TEXTURES, 1 );
}


/**************************************************************************\
* Step
*
* Called once per displayed frame.  Maze logic runs at a fixed 22 Hz;
* this routine always ends by drawing an interpolated frame so the
* picture stays smooth at the monitor's refresh rate.
*
\**************************************************************************/

void Step(void *data)
{
    static LARGE_INTEGER freq = {0};
    static LARGE_INTEGER last = {0};
    static double accum = 0.0;
    const double step_dt = MAZE_LOGIC_DT;
    int nsteps = 0;
    LARGE_INTEGER now;
    float alpha;

    if( freq.QuadPart == 0 ) {
        QueryPerformanceFrequency( &freq );
        QueryPerformanceCounter( &last );
        accum = 0.0;
        /* Build the first maze immediately so the first Draw is valid. */
        LogicTick();
        CaptureRenderSnap( &gCurrSnap );
        gPrevSnap = gCurrSnap;
        gInterpSnap = FALSE;
    }
    QueryPerformanceCounter( &now );
    accum += (double)(now.QuadPart - last.QuadPart) / (double)freq.QuadPart;
    last = now;
    /* Catch-up cap: ~3 logic ticks, so a hitch does not fast-forward. */
    if( accum > step_dt * 3.0 )
        accum = step_dt * 3.0;

    while( accum >= step_dt && nsteps < 3 )
    {
        accum -= step_dt;
        nsteps++;

        if( !gInterpSnap )
            gPrevSnap = gCurrSnap;
        LogicTick();
        CaptureRenderSnap( &gCurrSnap );
        if( gInterpSnap )
        {
            gPrevSnap = gCurrSnap;
            gInterpSnap = FALSE;
        }
    }

    alpha = (float)(accum / step_dt);
    ApplyLerpedSnap( &gPrevSnap, &gCurrSnap, alpha );
    Draw();
    ApplyRenderSnap( &gCurrSnap );

    MazeDiagFrame( now, freq );
}


void UpdateModes(void)
{
    /* Depth testing is enabled per frame in Render() when available. */
    if (maze_options.depth_test && gbMazeDepth)
    {
        glEnable(GL_DEPTH_TEST);
    }
    else
    {
        glDisable(GL_DEPTH_TEST);
    }
}

/**************************************************************************\
* Reshape
*
*       - called on resize, expose                                      
*       - always called on app startup                                  
*
\**************************************************************************/

void 
Reshape(int width, int height, void *data )
{
    gfAspect = height == 0 ? 1.0f: (float) width / (float) height;
}


/******************************Public*Routine******************************\
* VerifyTextureFiles
*
* Check that any user specified textures are valid
* - MUST be called at ss_Init, or any error msgs will not display properly
*
\**************************************************************************/

void VerifyTextureFiles(void)
{
    int i;

    ss_DisableTextureErrorMsgs();

    for (i = 0; i < NUM_SURFACES; i++) {
        if( gTexInfo[i].bTex && !gTexInfo[i].bDefTex ) {
            if( !ss_VerifyTextureFile( &gTexInfo[i].texFile ) )
                // use default texture
                gTexInfo[i].bDefTex = TRUE;
        }
    }
}

/******************************Public*Routine******************************\
* CalcRep
*
* Figure out repetion based on size.
*
* - Use 128 pixels as a unit repetition reference
* - Size is always a power of 2
*
\**************************************************************************/

static int
CalcRep( int size )
{
    double pow2;
    int pow2ref = 8;
    int rep;

    pow2 = log((double)size) / log((double)2.0);
    rep = 1 + pow2ref - (int)pow2;
    return rep; 
}

// tradeoff
#define MAX_TEX_DIM 128
//#define MAX_TEX_DIM 256

/******************************Public*Routine******************************\
* CalcTexRep
*
* Figure out texture repetition based on texture size.
*
* - mf: ? double for walls/ceiling ?
*
\**************************************************************************/

static void
CalcTexRep( TEXTURE *pTex, IPOINT2D *pTexRep )
{
    if( pTex->width >= MAX_TEX_DIM )
        pTexRep->x = 1;
    else
        pTexRep->x = CalcRep( pTex->width );

    if( pTex->height >= MAX_TEX_DIM )
        pTexRep->y = 1;
    else
        pTexRep->y = CalcRep( pTex->height );
}

/******************************Public*Routine******************************\
* LoadTextures
*
* Load textures from .bmp files or from embedded resources, using
* global texture info structure.
*
* For now, this also sets render modes, since if texturing is off for a
* surface, we always use RENDER_FLAT
*
\**************************************************************************/

static void 
LoadTextures(void)
{
    int i;
    TEXTURE *pTex = all_textures;
    TEX_ENV *pTexEnv = gTexEnv;
    TEX_RES *pTexRes;

    assert( (NUM_SURFACES + NUM_OBJECT_TEXTURES) == NUM_TEXTURES );

    // load surface textures (wall, floor, ceiling)

    for (i = 0; i < NUM_SURFACES; i++, pTex++, pTexEnv++) {
        maze_options.render[i] = RENDER_FLAT;
        if( gTexInfo[i].bTex ) {
            pTexEnv->pTex = pTex;
            pTexEnv->bTransp = FALSE;

            // Load user or default texture for the surface

            if( !gTexInfo[i].bDefTex && 
                ss_LoadTextureFile( &gTexInfo[i].texFile, pTex )) {
            } else
            {
                // Load default resource texture

                pTexRes = &gTexResSurf[ gTexInfo[i].iDefTex ];
                if( !ss_LoadTextureResource( pTexRes, pTex ) )
                    continue; 
    
                /* Animate A8 textures even without GL_EXT_paletted_texture
                   (software palette rotation uploads RGBA). */
                if( pTexRes->type == TEX_A8 )
                {
                    pTexEnv->bPalRot = TRUE;
                    pTexEnv->iPalRot = ss_iRand( 0xff );
                } else
                    pTexEnv->bPalRot = FALSE;
            }

            maze_options.render[i] = RENDER_TEXTURED;

            // Figure out texture repetition
            CalcTexRep( pTex, &pTexEnv->texRep );
            // We would have to set texture parameters per object here,
            // but we just use default ones already set by ss_LoadTexture*
        }
    }

    // load object textures

    pTexRes = gTexResObject;
    for( i = 0; i < NUM_OBJECT_TEXTURES; i++, pTex++, pTexEnv++, pTexRes++ ) {
        if( ss_LoadTextureResource( pTexRes, pTex ) )
            pTexEnv->pTex = pTex;
        else
            pTexEnv->pTex = NULL;

        pTexEnv->bTransp = FALSE;

        // For now we don't do palrot's on any of the object textures
        pTexEnv->bPalRot = FALSE;
        // No repetition
        pTexEnv->texRep.x = pTexEnv->texRep.y = 1;
    }

    // Set transparency for some of the textures
    ss_SetTextureTransparency( gTexEnv[TEX_START].pTex, 0.42f, FALSE );
    ss_SetTextureTransparency( gTexEnv[TEX_END].pTex, 0.4f, FALSE );
    ss_SetTextureTransparency( gTexEnv[TEX_AD].pTex, 0.4f, FALSE );

    // Enable transparency for some of the texture environments
    gTexEnv[TEX_START].bTransp = TRUE;
    gTexEnv[TEX_END].bTransp = TRUE;
    gTexEnv[TEX_AD].bTransp = TRUE;
}

void UseTextureEnv( TEX_ENV *pTexEnv )
{
    static HTEXTURE hCurTex = (HTEXTURE) -1;
    HTEXTURE hTex = pTexEnv->pTex;

    // We cache the current texture for 'no texture object' case

    if( !ss_TextureObjectsEnabled() &&
        (hCurTex == hTex) )
        return; // same texture, no need to send it down

    // Make this texture current

    ss_SetTexture( hTex );

    // Set texture palette if necessary

    if( pTexEnv->bPalRot &&
        !ss_TextureObjectsEnabled() && 
        ss_PalettedTextureEnabled() ) {

        // We need to send down the (rotated) palette
        ss_SetTexturePalette( hTex, pTexEnv->iPalRot );
    }

    hCurTex = hTex;
}

/******************************Public*Routine******************************\
* RotateTexturePalettes
*
* If paletted texturing is enabled, go through the supplied list of texture
* environments, and if any have a palette, increment its rotation by the
* supplied iRot value.
*
\**************************************************************************/

void
RotateTexturePalettes( TEX_ENV *pTexEnv, int count, int iRot )
{
    /* Software RGBA path still supports palette rotation via index_data. */
    if( !pTexEnv )
        return;


    for( ; count; count--, pTexEnv++ ) {

        if( !pTexEnv->pTex || !pTexEnv->pTex->pal )
            continue;

        if( pTexEnv->bPalRot ) {
            // increment palette rotation
            pTexEnv->iPalRot += iRot;
            if( pTexEnv->iPalRot >= pTexEnv->pTex->pal_size )
                pTexEnv->iPalRot = 0;
            // Only send down the new palette if texture objects are enabled,
            // since otherwise it will be sent down when texture is 
            // 'made current'
            if( ss_TextureObjectsEnabled() ) {
                ss_SetTexturePalette( pTexEnv->pTex, pTexEnv->iPalRot );
            }
        }
    }
}

/******************************Public*Routine******************************\
* InitStretchInfo
*
\**************************************************************************/

static void
InitStretchInfo( STRETCH_INFO *pStretch )
{
    pStretch->baseWidth = 320;
    pStretch->baseHeight = 200;
    pStretch->bRatioMode = FALSE;
}

/******************************Public*Routine******************************\
* SetFloaterInfo
*
* Set the size and position of the floating child window
*
\**************************************************************************/


static void 
SetFloaterInfo( ISIZE *pParentSize, CHILD_INFO *pChild )
{
    float hdtvAspect = 9.0f / 16.0f;
    ISIZE *pChildSize = &pChild->size;

    // Set width according to user-specified size
    // (giSize range is 0..100)
    // set min size as 1/3 parent width
    pChildSize->width = 
            (int) ((0.333f + 2.0f*giSize/300.0f) * pParentSize->width);

    // Scale height for hdtv aspect ratio
    pChildSize->height = (int) (hdtvAspect * pChildSize->width + 0.5f);
    // Ensure height not too big
    SS_CLAMP_TO_RANGE2( pChildSize->height, 0, pParentSize->height );

    pChild->pos.x = (pParentSize->width - pChildSize->width) / 2;
    pChild->pos.y = (pParentSize->height - pChildSize->height) / 2;
}

/******************************Public*Routine******************************\
* ss_Init
*
* Initialize - called on first entry into ss.
* Called BEFORE gl is initialized!
* Just do basic stuff here, like set up callbacks, verify dialog stuff, etc.
*
* Fills global SSContext structure with required data, and returns ptr
* to it.
*
\**************************************************************************/

SSContext *
ss_Init( void )
{
    getIniSettings();

    VerifyTextureFiles();

    // Set callbacks

    ss_InitFunc( maze_Init );
    ss_UpdateFunc( Step );
    ss_ReshapeFunc( Reshape );

    /* v1.0.2: always ask for a depth buffer (the chooser prefers 24-bit
       on the GPU) so the whole maze can be drawn without edge pop-in. */
    gssc.depthType = SS_DEPTH16;

    // Currently stretch and floater mutex
    gssc.bDoubleBuf = TRUE; // will get turned off if stretch used
    if( gbTurboMode ) {
        /* Full Screen: render natively at the desktop resolution.
           Do not stretch a 320x200 buffer (broken on modern Windows/GPUs). */
        gssc.bFloater = FALSE;
        gssc.bStretch = FALSE;
    } else {
        // A static centered floating window is created in the main window
        FLOATER_INFO *pFloater = &gssc.floaterInfo;

        gssc.bFloater = TRUE;
        gssc.bStretch = FALSE;
        pFloater->bMotion = FALSE;
        pFloater->ChildSizeFunc = SetFloaterInfo;
    }

    return &gssc;
}

/* v1.0.2: trilinear mipmaps + anisotropic filtering on every texture.
   Plain GL_NEAREST minification made distant brick / floor / ceiling
   texels crawl and shimmer at 1440p, which reads as ghosting and trails
   when the view glides smoothly at 240 Hz.  Magnification stays
   GL_NEAREST so walls up close keep the original crisp 1996 texels.
   GL_GENERATE_MIPMAP keeps the mip chain current when the psychedelic
   textures re-upload their rotated palette. */
#ifndef GL_GENERATE_MIPMAP
#define GL_GENERATE_MIPMAP 0x8191
#endif
#ifndef GL_TEXTURE_MAX_ANISOTROPY_EXT
#define GL_TEXTURE_MAX_ANISOTROPY_EXT 0x84FE
#define GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT 0x84FF
#endif

static BOOL gbMipmaps = FALSE;

static void SetupTextureFiltering(void)
{
    const char *ver = (const char *)glGetString(GL_VERSION);
    const char *ext = (const char *)glGetString(GL_EXTENSIONS);
    int major = 0, minor = 0, i;
    GLfloat maxAniso = 0.0f;

    if( !ss_TextureObjectsEnabled() )
        return;
    if( ver )
        sscanf( ver, "%d.%d", &major, &minor );
    if( !(major > 1 || (major == 1 && minor >= 4)) &&
        !(ext && strstr(ext, "GL_SGIS_generate_mipmap")) )
        return;
    if( ext && strstr(ext, "GL_EXT_texture_filter_anisotropic") )
    {
        glGetFloatv(GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT, &maxAniso);
        if( maxAniso > 16.0f ) maxAniso = 16.0f;
    }

    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    for( i = 0; i < NUM_TEXTURES; i++ )
    {
        TEXTURE *pTex = &all_textures[i];
        if( !pTex->texObj || !pTex->data || pTex->width <= 0 )
            continue;
        glBindTexture(GL_TEXTURE_2D, pTex->texObj);
        glTexParameteri(GL_TEXTURE_2D, GL_GENERATE_MIPMAP, GL_TRUE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        if( maxAniso > 1.0f )
            glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MAX_ANISOTROPY_EXT, maxAniso);
        /* Re-specify level 0 so the mip chain is generated now. */
        glTexImage2D(GL_TEXTURE_2D, 0,
                     (pTex->components == 4 || pTex->format == GL_BGRA_EXT ||
                      pTex->format == GL_RGBA) ? GL_RGBA : pTex->components,
                     pTex->width, pTex->height, 0, pTex->format,
                     GL_UNSIGNED_BYTE, pTex->data);
    }
    glBindTexture(GL_TEXTURE_2D, 0);
    gbMipmaps = TRUE;
}

/******************************Public*Routine******************************\
* maze_Init
*
* Initializes OpenGL state
*
\**************************************************************************/
void
maze_Init( void *data )
{
    float fv4[4];

    if (!FxInitialize(FA_TABLE_SIZE, 0))
    {
        printf("FxInit failed\n");
        exit(1);
    }

    glShadeModel( GL_FLAT );
    glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);

    glClearDepth(1);
    
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_DECAL);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glHint(GL_PERSPECTIVE_CORRECTION_HINT, GL_NICEST);

    if( (giImageQual == IMAGEQUAL_DEFAULT) || gbTurboMode ) {
        maze_options.bDither = FALSE;
        glDisable( GL_DITHER );
    } else {
        maze_options.bDither = TRUE;
        glEnable( GL_DITHER );
    }

    // Load textures and set render modes
    LoadTextures();
    
    fv4[0] = MAZE_SIZE/2.0f;
    fv4[1] = MAZE_SIZE/2.0f;
    fv4[2] = 10.0f;
    fv4[3] = 1.0f;
    glLightfv(GL_LIGHT0, GL_POSITION, fv4);
    glEnable(GL_LIGHT0);

    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    
    // Check which texture environment function to use for objects
    if( ss_fOnGL11() )
        gTexEnvMode = GL_REPLACE;
    else
        gTexEnvMode = GL_MODULATE; 

    maze_walls_list = glGenLists(1);

    {
        GLint depthBits = 0;
        glGetIntegerv(GL_DEPTH_BITS, &depthBits);
        gbMazeDepth = (depthBits >= 16);
        maze_options.depth_test = gbMazeDepth;
    }
    
    UpdateModes();

    SetupTextureFiltering();

    /* Lock presentation to the monitor refresh (240 Hz on this machine)
       so the idle render loop in GLSCRNSV.CXX is not an uncapped spin. */
    {
        typedef BOOL (WINAPI *PFNWGLSWAPINTERVALEXTPROC)(int);
        typedef int (WINAPI *PFNWGLGETSWAPINTERVALEXTPROC)(void);
        PFNWGLSWAPINTERVALEXTPROC pSwapInterval =
            (PFNWGLSWAPINTERVALEXTPROC) wglGetProcAddress("wglSwapIntervalEXT");
        PFNWGLGETSWAPINTERVALEXTPROC pGetSwapInterval =
            (PFNWGLGETSWAPINTERVALEXTPROC) wglGetProcAddress("wglGetSwapIntervalEXT");
        BOOL bSwapOk = FALSE;
        if( pSwapInterval )
            bSwapOk = pSwapInterval(1);

        if( GetEnvironmentVariableA( "SSMAZE_DIAG", gszDiag, MAX_PATH ) == 0 ||
            gszDiag[0] == 0 )
            gszDiag[0] = 0;
        else {
            GLint depthBits = 0, maxAniso = 0;
            GLint vp[4] = {0,0,0,0};
            glGetIntegerv(GL_DEPTH_BITS, &depthBits);
            glGetIntegerv(GL_VIEWPORT, vp);
            _snprintf( gszDiagHead, sizeof(gszDiagHead)-1,
                "ssmaze v1.0.2 diag\nrenderer=%s\nvendor=%s\nversion=%s\n"
                "depth_bits=%d draw_all=%d tex_objects=%d gl11=%d\n"
                "swap_interval_set=%d swap_interval_now=%d\n"
                "viewport=%dx%d aspect=%.4f turbo=%d mipmaps=%d\n",
                (const char *)glGetString(GL_RENDERER),
                (const char *)glGetString(GL_VENDOR),
                (const char *)glGetString(GL_VERSION),
                depthBits, gbMazeDepth, ss_TextureObjectsEnabled(), ss_fOnGL11(),
                bSwapOk, pGetSwapInterval ? pGetSwapInterval() : -1,
                vp[2], vp[3], gfAspect, gbTurboMode, gbMipmaps );
        }
    }
}
