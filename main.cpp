#include <cstdlib> // included first

#ifdef __APPLE__
    #include <GLUT/glut.h>
#else
    #include <GL/glut.h>
    #define HAPTIC
#endif

#define CONSTANT_UPDATE
//#define ALLOW_ADJUSTMENT

#define PIP_ZOOM 1.0
#define TOTAL_OBSERVATIONS 6

#include <iostream>
#include <string>
#include <ctime>
#include "chronoTimekeep.h"

#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"
#include "alignedImage.h"
#include "saveLoader.h"
#include "imageObservations.h"
using namespace std;

#ifdef HAPTIC
#include <windows.h>
#include <HL/hl.h>
#include <HDU/hduMatrix.h>
#include <HDU/hduError.h>
#include <HLU/hlu.h>

/* Haptic device and rendering context handles. */
static HHD ghHD = HD_INVALID_HANDLE;
static HHLRC ghHLRC = 0;

/* Shape id for shape we will render haptically. */
HLuint gSurfaceShapeID;

#define CURSOR_SCALE_SIZE 60
static double gCursorScale = 1;
static GLuint gCursorDisplayList = 0;

#endif

#define PRG_NAME "stereo_align"
#define MOVEMENT_RATE 0.004

alignedImage* leftImage;
alignedImage* rightImage;

const int FPS = 60;
const int fpsDispInterval = 100; //Rate to update FPS count
const int interval = 1000 / FPS; //Rate to actually redraw
Timer* fpsInterfalTimer = new Timer();
Timer* frameInterfalTimer = new Timer();

//FPS counting
double actualFPS = 0;
double displayedFPS = 0;
int frames = 0;

//Mouse tracking
int isDragging = 0;
int lastMouseX = 0;
int lastMouseY = 0;
int clickedButton = -1;

//Toggles
int stereoView = 1;
int hapticMode = 0;
int showHud = 0;

//Zoom and scrolling
double zoom = 2;
double xCam = 0;
double yCam = 0;
double eyeSepAdj = 0;

int usingHaptics = 0;

//Observations
//vector<int> left_x_obs;
//vector<int> left_y_obs;
//vector<int> right_x_obs;
//vector<int> right_y_obs;

//Haptic (or simulated mouse) coords
double obsX = 0;
double obsY = 0;

double storedLeftImageX = 0;
double storedLeftImageY = 0;
double storedRightImageX = 0;
double storedRightImageY = 0;

//Decide what image to observe
int observing = 0;
imageObservations* observations = new imageObservations();

enum programState {
	INTRO,
	OBSERVING,
	CONFIRMING,
	EXITING,
    ERRORING,
};

programState currentState = INTRO;
std::time_t now = std::time(nullptr);
std::tm* localTime = std::localtime(&now);
string filename = "observations/obs_"+to_string(localTime->tm_hour)+"_" + to_string(localTime->tm_min) + "_"+to_string(localTime->tm_sec) + ".txt";

string getYesNo(int condition) {
    if (condition) return "Yes";
    return "No";
}

void calculateFPS() {
    frames++;
    double period = fpsInterfalTimer->timeSinceLastCall();
    if (period>1.0) {
        actualFPS = frames/period;
        fpsInterfalTimer->resetTime();
        frames=0;
    }
}

void makeObservation() {
	if (currentState != OBSERVING) return;  
	//Transform obsX and obsY (would be in 0-1 relative to camera zooming) to actual image coordinates
    double ndcX = obsX * 2.0 - 1.0;
    double ndcY = obsY * 2.0 - 1.0;
    double transformedX = (ndcX / zoom - xCam + 1.0) / 2.0;
    double transformedY = (ndcY / zoom - yCam + 1.0) / 2.0;
    if (observing==0) {
        storedLeftImageX = transformedX;
        storedLeftImageY = transformedY;
    }
    else {
		storedRightImageX = transformedX;
		storedRightImageY = transformedY;
		currentState = CONFIRMING;
		
    }
    observing = !observing;
}

void saveObvervations() {
    zoom = 2;
    xCam = 0;
    yCam = 0;
    int status = observations->saveToFile(filename);
    if (status) currentState = EXITING;
    else currentState = ERRORING;
}

void drawBitmapText(float x, float y, const std::string& text) {
    int height = glutGet(GLUT_WINDOW_HEIGHT);
    y = height-y-18;
    glColor3f(1.0f, 1.0f, 1.0f); 
    glRasterPos2f(x, y);
    for (char c : text) {
        glutBitmapCharacter(GLUT_BITMAP_HELVETICA_18, c);
    }
}

void cross(double x, double y, double arm) {
    x-=0.5;
    y-=0.5;
    x*=2;
    y*=2; //transform 0-1 to -1-1 space;
    glPushMatrix();
    glColor3f(1.0, 1.0, 1.0);
    glLoadIdentity();
    glLineWidth(2.0f);
    glBegin(GL_LINES);
    glVertex2d(x-arm,y); glVertex2d(x+arm,y);
    glVertex2d(x,y-arm); glVertex2d(x,y+arm);
    glEnd();
    glPopMatrix();
}

void crossObs(double x, double y, double arm, double col, double rotate = 0.0, double xOff = 0.0, double yOff = 0.0) {
    x -= 0.5;
    y -= 0.5;
    x *= 2;
    y *= 2; //transform 0-1 to -1-1 space;
    x -= xOff;
    y -= yOff;
    //rotate about true center similar to image
    rotate = rotate*3.14159/180;
    double xprime = x*cos(rotate)-y*sin(rotate);
    double yprime = x*sin(rotate)+y*cos(rotate);
    x = xprime+xOff;
    y = yprime+yOff;
    glPushMatrix();
    glColor3f(1.0, col, 0.0);
    glBegin(GL_LINES);
    glLineWidth(2.0f);
    glVertex2d(x - arm, y); glVertex2d(x + arm, y);
    glVertex2d(x, y - arm); glVertex2d(x, y + arm);
    glEnd();
    glPopMatrix();
}

void drawCrossesOnObsPoints(int drawRightSide, int rotateImages=0) {
    int numObs = observations->getNumObservations();

    for (int i = 0; i < numObs; i++) {
        double leftX = observations->getLeftObservationX(i);
        double leftY = observations->getLeftObservationY(i);

        double rightX = observations->getRightObservationX(i);
        double rightY = observations->getRightObservationY(i);

		if (!drawRightSide) {
            crossObs(leftX, leftY, 0.01, 0.5, leftImage->getRotationAngle()*rotateImages, leftImage->getXAlign()*rotateImages, leftImage->getYAlign()*rotateImages);
        }
        else
            crossObs(rightX, rightY, 0.01, 0.5, rightImage->getRotationAngle()*rotateImages, rightImage->getXAlign()*rotateImages, rightImage->getYAlign()*rotateImages);
    }
}

void drawCube(double x, double y, double w, double h) {
    glPushMatrix();
    glLoadIdentity();
    glTranslated(x, y, 0);
    glScaled(w,h,0);
    glBegin(GL_QUADS);
        glColor3f(0.0f, 0.1f, 0.2f);   

        glVertex2f(-0.5f, -0.5f);      // Bottom-left

        glVertex2f(0.5f, -0.5f);       // Bottom-right

        glVertex2f(0.5f, 0.5f);        // Top-right
        
        glVertex2f(-0.5f, 0.5f);        // Top-left
    glEnd();
    glDisable(GL_TEXTURE_2D);
    glPopMatrix();
}

#ifdef HAPTIC
void drawHapticCursor()  //Taken from testTeapotHaptic Lab. Credit: Song Ho Ahn. Y. Hu, L. Ghaemi Dizaji
{

    glPushAttrib(GL_CURRENT_BIT | GL_ENABLE_BIT | GL_LIGHTING_BIT);
    glMatrixMode(GL_MODELVIEW);
    glPushMatrix();
    glLoadIdentity();

    //Get haptic cursor pos
    HLdouble proxyPosition[3];
    hlGetDoublev(HL_PROXY_POSITION, proxyPosition);

    double x = proxyPosition[0];
    double y = proxyPosition[1];
    double z = proxyPosition[2];

    obsX = (x + 1.0) / 2.0;
    obsY = (y + 1.0) / 2.0;

    glPopMatrix();
    glPopAttrib();
}

void HLCALLBACK touchShapeCallback(HLenum event, HLuint object, HLenum thread,
    HLcache* cache, void* userdata)
{

}

void HLCALLBACK hlButtonDownCB(HLenum event, HLuint object,
    HLenum thread, HLcache* cache,
    void* userdata)
{
	makeObservation();
}

void drawSceneHaptics()
{
    hlBeginFrame();

    hlMaterialf(HL_FRONT_AND_BACK, HL_STIFFNESS, 0.7f);
    hlMaterialf(HL_FRONT_AND_BACK, HL_DAMPING, 0.1f);

    if (hapticMode) {
        hlMaterialf(HL_FRONT_AND_BACK, HL_STATIC_FRICTION, 0.0f);
        hlMaterialf(HL_FRONT_AND_BACK, HL_DYNAMIC_FRICTION, 0.0f);
    }
    else {
        hlMaterialf(HL_FRONT_AND_BACK, HL_STATIC_FRICTION, 1.0f);
        hlMaterialf(HL_FRONT_AND_BACK, HL_DYNAMIC_FRICTION, 1.0f);
    }

    glMatrixMode(GL_MODELVIEW);
    glPushMatrix();
    glLoadIdentity();

    hlBeginShape(HL_SHAPE_FEEDBACK_BUFFER, gSurfaceShapeID);

    glBegin(GL_QUADS);
        glVertex3d(-5.2, -5.2, 0.0);
        glVertex3d( 5.2, -5.2, 0.0);
        glVertex3d( 5.2,  5.2, 0.0);
        glVertex3d(-5.2,  5.2, 0.0);
    glEnd();

    hlEndShape();

    glPopMatrix();

    hlEndFrame();
    hlCheckEvents();
}
#endif

void drawText(int width, int height) {
    glPushMatrix();
    gluOrtho2D(0, width, 0, height);

    double xSeperation = rightImage->getXAlign() - leftImage->getXAlign();
    double ySeperation = rightImage->getYAlign() - leftImage->getYAlign();
    if (showHud) {
        //Text

        string HUDTXT[] = {
            "ENSF545A5 Gavin+Kewei: Photogrammetry Obs Tool",
            "FPS: "+to_string(displayedFPS),
            "Seperation: " + to_string(xSeperation) + ", " + to_string(ySeperation),
            "Rotation: " + to_string(leftImage->getRotationAngle()) + ", " + to_string(rightImage->getRotationAngle()), 
    #ifdef ALLOW_ADJUSTMENT
            "Adjustments enabled: Move (Mouse), Rotate (c,v)",
    #else
            "Adjustments disabled (eye adjustments can be done with z, x)",
    #endif
            "Hide HUD (h), Exit fullscreen (p), Quit (esc)",
            "Pan (w,s,a,d), Zoom (q,e)",
            "Window: "+to_string(width)+"x"+to_string(height),
            "Stereo Mode (space): "+getYesNo(stereoView),
            "Haptic Device Connected: " + getYesNo(usingHaptics),
            "Haptic Mode (1): "+to_string(hapticMode+1),
            "Observing: ("+to_string(obsX)+","+to_string(obsY)+")",
			"Left image obs: (" + to_string(storedLeftImageX) + "," + to_string(storedLeftImageY) + ")",
        };
        int HUDlength = 13;
        for (int i=0; i<HUDlength; i++) drawBitmapText(0,18*i,HUDTXT[i]);
    } else {
        string HUDTXT[] = {
            "ENSF545A5 Gavin+Kewei: Photogrammetry Obs Tool",
            "FPS: "+to_string(displayedFPS),
            "Pan: w,s,a,d",
            "Zoom: q,e",
            "Adjust seperation: z,x",
            "Make observation: Haptic device button",
            "Haptic Mode: "+to_string(hapticMode+1),
            "Observations: "+to_string(observations->getNumObservations()),
        };
        int HUDlength = 8;
        for (int i=0; i<HUDlength; i++) drawBitmapText(0,18*i,HUDTXT[i]);
    }
    string obsText = "";
    string obsText2 = "";

    switch (currentState)
    {
    case INTRO:
        obsText = "Welcome! Use the haptic device to make observations! (Press Enter to start)";
        obsText2 = "Controls: Pan view (wsad), Zoom (qe), Adjust 3D (zx)";
        break;
    case OBSERVING:
        if (observing == 0) {
            obsText = "Observing Left Image";
        }
        else {
            obsText = "Observing Right Image";
        }
        break;
    case CONFIRMING:
        obsText = "Confirm observation with Enter, or reject observation with Backspace";
        break;
    case EXITING:
        obsText = "Observations have been completed! Thank you for participating";
        obsText2 = "File: "+filename;
        break;
    case ERRORING:
        obsText = "Error saving file! Unfortunately observations will be lost!";
        obsText2 = "File: "+filename;
        break;
    default:
        break;
    }

    drawBitmapText(0,height/4-40,obsText);
    drawBitmapText(0, height / 4-20, obsText2);

    glPopMatrix();
}

void drawViewports() {
    drawCube(0, 0, 5, 5);

    if (observing) {
        leftImage->drawWithoutRotate();
        rightImage->drawWithoutRotate();
        drawCrossesOnObsPoints(1);
    }
    else {
        rightImage->drawWithoutRotate();
        leftImage->drawWithoutRotate();
        drawCrossesOnObsPoints(0);
    }

    if (currentState == OBSERVING) cross(obsX, obsY, 0.5);
}


void drawObservingScene(double width, double height) {
    if (stereoView) {
        glViewport(width / 4, 0, width / 4, height * .75);
        glTranslated(eyeSepAdj,0,0);
        leftImage->draw();
        if (currentState == CONFIRMING) crossObs(storedLeftImageX, storedLeftImageY, 0.01, 0.0, leftImage->getRotationAngle(), leftImage->getXAlign(), leftImage->getYAlign());
        drawCrossesOnObsPoints(0,1);

        glViewport((width * 3) / 4, 0, width / 4, height * .75);
        glTranslated(-eyeSepAdj*2,0,0);
        rightImage->draw();
        if (currentState == CONFIRMING) crossObs(storedRightImageX, storedRightImageY, 0.01, 0.0, rightImage->getRotationAngle(), rightImage->getXAlign(), rightImage->getYAlign());
        drawCrossesOnObsPoints(1,1);

         glTranslated(eyeSepAdj,0,0);

        glScaled(PIP_ZOOM, PIP_ZOOM, 1);

        //Draw mini viewports
        if (currentState == CONFIRMING) {
            glViewport(0, height/4, width / 8, height * (.75 / 2));
            leftImage->drawWithoutRotate();
            drawCrossesOnObsPoints(0);
            crossObs(storedLeftImageX, storedLeftImageY, 0.01, 0.0);

            glViewport(width / 8, height / 4, width / 8, height * (.75 / 2));
            rightImage->drawWithoutRotate();
            drawCrossesOnObsPoints(1);
            crossObs(storedRightImageX, storedRightImageY, 0.01, 0.0);

            glViewport(width / 2, height / 4, width / 8, height * (.75 / 2));
            leftImage->drawWithoutRotate();
            drawCrossesOnObsPoints(0);
            crossObs(storedLeftImageX, storedLeftImageY, 0.01, 0.0);

            glViewport(width / 2 + width / 8, height / 4, width / 8, height * (.75 / 2));
            rightImage->drawWithoutRotate();
            drawCrossesOnObsPoints(1);
            crossObs(storedRightImageX, storedRightImageY, 0.01, 0.0);
        }
        else {
            glViewport(0, 0, width / 4, height * .75);
            drawViewports();
            glViewport(width / 2, 0, width / 4, height * .75);
            drawViewports();
        }
    }
    else {
        glViewport(0, 0, width, height);
        leftImage->draw(0.5);
        rightImage->draw(0.5);
    }
}

void display() {
    if (frameInterfalTimer->timeSinceLastCall()<interval/1000.0f) return; //this stops an odd glitch where display() is called twice, no need to render twice
    frameInterfalTimer->resetTime();

    int width = glutGet(GLUT_WINDOW_WIDTH);
    int height = glutGet(GLUT_WINDOW_HEIGHT);

    glClear(GL_COLOR_BUFFER_BIT); //clear screen

    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    glOrtho(-1, 1, -1, 1, -1, 1);

    glMatrixMode(GL_MODELVIEW); //model view
    glLoadIdentity();

    glScaled(zoom,zoom,1);
    glTranslated(xCam,yCam,0);

    glEnable(GL_BLEND); //enable transparency
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    drawObservingScene(width, height);
    
    glViewport(0,0,width,height);

#ifdef HAPTIC
    if (usingHaptics) {
        glTranslated(-xCam, -yCam, 0);
        glScaled(1/ PIP_ZOOM, 1/ PIP_ZOOM, 1);
        glScaled(1 / zoom, 1 / zoom, 1); //fix scaling issue
        drawSceneHaptics();
        drawHapticCursor();
    }
#endif

    glDisable(GL_BLEND);

    glMatrixMode(GL_MODELVIEW); //model view
    glLoadIdentity();
    if (stereoView) {
        glViewport(0,0,width/5,height);
        drawText(width/2, height);

        glViewport(width/2,0,width/5,height);
        drawText(width/2, height);
    } else {
        drawText(width, height);
    }

    glutSwapBuffers();
    calculateFPS();
}

void keyboard(unsigned char key, int x, int y) {
    if (currentState == EXITING) {
        if (key==27) std::exit(0);
        return;
    }
    switch (key) {
        case 27:
#ifdef ALLOW_ADJUSTMENT
			saveToFile(leftImage->getXAlign(), leftImage->getYAlign(), rightImage->getXAlign(), rightImage->getYAlign(), leftImage->getRotationAngle(), rightImage->getRotationAngle());
#endif
            std::exit(0);
            break;
        case 's':
            yCam+=0.25/zoom;
            break;
        case 'w':
            yCam+=-0.25/zoom;
            break;
        case 'd':
            xCam-=0.25/zoom;
            break;
        case 'a':
            xCam+=0.25/zoom;
            break;
        case 'q':
            if (zoom>=1) zoom/=2;
            break;
        case 'e':
            if (zoom<8) zoom*=2;
            break;
        case ' ':
#ifdef ALLOW_ADJUSTMENT
            stereoView=!stereoView;
#endif
            break;
        case '1':
            if (currentState==INTRO) hapticMode=!hapticMode;
            break;
        case 'p':
            glutReshapeWindow(300, 300);
            break;
        case 'h':
            showHud=!showHud;
            break;
        case 'z':
            eyeSepAdj+=0.004;
            break;
        case 'x':
            eyeSepAdj-=0.004;
            break;
#ifdef ALLOW_ADJUSTMENT
        case 'c':
			leftImage->rotateAdd(20);
			break;
        case 'v':
            leftImage->rotateAdd(-20);
            break;
#endif
        case 13: //enter
            if (currentState==CONFIRMING) {
                observations->addObservation(storedLeftImageX, storedLeftImageY, storedRightImageX, storedRightImageY, hapticMode);
                currentState = OBSERVING;
                if (observations->getNumObservations()>=TOTAL_OBSERVATIONS) {
                    saveObvervations();
                    currentState = EXITING;
                }
            } else if (currentState==INTRO) {
                zoom = 8;
                currentState = OBSERVING;
			}
			break;
		case 8: //backspace
        case '/':
            if (currentState==CONFIRMING) {
                currentState = OBSERVING;
            }
			break;
    }
    glutPostRedisplay();
}

void mouseCallback(int button, int state, int x, int y) {
#ifdef ALLOW_ADJUSTMENT
    if (state == GLUT_DOWN) {
        isDragging = 1;
        clickedButton = button; 
        lastMouseX = x;
        lastMouseY = y;
    } else if (state == GLUT_UP) {
        isDragging = 0;
        clickedButton = -1;
    }
#endif
    if (!usingHaptics) {
        if (state == GLUT_DOWN) {
            makeObservation();
        }
    }
}

void passiveMotion(int x, int y) {
    if (!usingHaptics) {
        int width = glutGet(GLUT_WINDOW_WIDTH);
        int height = glutGet(GLUT_WINDOW_HEIGHT);

        obsX = x*1.0/width;
        obsY = 1.0-(y*1.0/height);
    }
}

void motionCallback(int x, int y) {
    int width = glutGet(GLUT_WINDOW_WIDTH);
    if (stereoView) width/=2;
    int height = glutGet(GLUT_WINDOW_HEIGHT);
    if (isDragging) {
        int deltaX = x - lastMouseX;
        int deltaY = y - lastMouseY;

        double moveX = deltaX*1.0/width*2/zoom;
        double moveY = -deltaY*1.0/height*2/zoom;


        if (clickedButton == GLUT_LEFT_BUTTON) {
            leftImage->alignAdd(moveX,moveY);
        } else if (clickedButton == GLUT_RIGHT_BUTTON) {
            rightImage->alignAdd(moveX,moveY);
        }

        lastMouseX = x;
        lastMouseY = y;

        glutPostRedisplay(); 
    }
}

//In case we decide for a constant FPS update
void timer(int value) {
    glutTimerFunc(interval, timer, 0); 
    glutPostRedisplay(); 
}

void idleFunc() {
    glutPostRedisplay(); 
}

void fps_timer(int value) {
    displayedFPS = actualFPS;
    glutTimerFunc(fpsDispInterval, fps_timer, 0); 
}


void initHL() { //Taken from testTeapotHaptic Lab. Credit: Song Ho Ahn. Y. Hu, L. Ghaemi Dizaji
#ifdef HAPTIC
    HDErrorInfo error;

    ghHD = hdInitDevice(HD_DEFAULT_DEVICE);
    if (HD_DEVICE_ERROR(error = hdGetError()))
    {
        hduPrintError(stderr, &error, "Failed to initialize haptic device");
        return;
    }

	usingHaptics = 1;


    ghHLRC = hlCreateContext(ghHD);
    hlMakeCurrent(ghHLRC);

    hlWorkspace(-80, -80, -70, 80, 80, 20);

    hlMatrixMode(HL_TOUCHWORKSPACE);
    hlLoadIdentity();
    hlOrtho(-1, 1, -1, 1, -1, 1);

    // Generate id's for the teapot shape and the sphere shape.
    gSurfaceShapeID = hlGenShapes(1);

    // Setup event callbacks.
    hlAddEventCallback(HL_EVENT_TOUCH, HL_OBJECT_ANY, HL_CLIENT_THREAD,
        &touchShapeCallback, NULL);

    hlAddEventCallback(HL_EVENT_1BUTTONDOWN, HL_OBJECT_ANY,
        HL_CLIENT_THREAD, hlButtonDownCB, NULL);

    hlTouchableFace(HL_FRONT); // define force feedback from front faces of teapot
#endif
}

int main(int argc, char** argv) {
    glutInit(&argc, argv);
    glutInitDisplayMode(GLUT_DOUBLE | GLUT_RGBA);
    
    glutCreateWindow(PRG_NAME);
    glutFullScreen();

    glClearColor(0.2f, 0.2f, 0.2f, 1.0f);

    glutDisplayFunc(display);
    glutKeyboardFunc(keyboard);

    glutMouseFunc(mouseCallback);
    glutMotionFunc(motionCallback);
    glutPassiveMotionFunc(passiveMotion);

#ifdef CONSTANT_UPDATE
    //glutTimerFunc(0, timer, 0);
    glutIdleFunc(idleFunc);
#endif

    glutTimerFunc(0, fps_timer, 0);

    initHL();

    int widthL, heightL, nrChannelsL;
    unsigned char *dataL = stbi_load("images/dec_1_027_d.jpg", &widthL, &heightL, &nrChannelsL, 0); 
    int widthR, heightR, nrChannelsR;
    unsigned char *dataR = stbi_load("images/dec_1_028_d.jpg", &widthR, &heightR, &nrChannelsR, 0); 

    if (!dataL || !dataR) {
        cout << "Failed to load textures!" << endl;
        std::exit(0);
    }

    //Setup objects
    unsigned int leftImageTID;
    glGenTextures(1, &leftImageTID);
    glBindTexture(GL_TEXTURE_2D, leftImageTID);
    leftImage = new alignedImage(leftImageTID);

    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, widthL, heightL, 0, GL_RGB, GL_UNSIGNED_BYTE, dataL);
    //glGenerateMipmap(GL_TEXTURE_2D);

    unsigned int rightImageTID;
    glGenTextures(1, &rightImageTID);
    glBindTexture(GL_TEXTURE_2D, rightImageTID);
    rightImage = new alignedImage(rightImageTID);

    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, widthR, heightR, 0, GL_RGB, GL_UNSIGNED_BYTE, dataR);
    //glGenerateMipmap(GL_TEXTURE_2D);

	double leftXAlign, leftYAlign, rightXAlign, rightYAlign;
	leftXAlign = leftYAlign = rightXAlign = rightYAlign = 0;
	double leftRotationAngle = 0, rightRotationAngle = 0;

    loadFromFile(leftXAlign, leftYAlign, rightXAlign, rightYAlign, leftRotationAngle, rightRotationAngle);
	leftImage->align(leftXAlign, leftYAlign);
	rightImage->align(rightXAlign, rightYAlign);
	leftImage->rotate(leftRotationAngle);
	rightImage->rotate(rightRotationAngle);

    glutMainLoop();
    return 0;
}
