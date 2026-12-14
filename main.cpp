#include <GL/gl.h>
#include <GL/glx.h>
#include <X11/Xlib.h>
#include <X11/keysym.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <iostream>
#include <thread>

namespace {

// X11のウィンドウとOpenGLコンテキストを、終了時にまとめて解放する。
struct Graphics {
    Display* display = nullptr;
    Window window = 0;
    Colormap colormap = 0;
    GLXContext context = nullptr;

    ~Graphics() {
        if (!display) return;
        if (context) {
            glXMakeCurrent(display, None, nullptr);
            glXDestroyContext(display, context);
        }
        if (window) XDestroyWindow(display, window);
        if (colormap) XFreeColormap(display, colormap);
        XCloseDisplay(display);
    }
};

void drawCube() {
    constexpr float vertices[8][3] = {
        {-1, -1, -1}, {1, -1, -1}, {1, 1, -1}, {-1, 1, -1},
        {-1, -1,  1}, {1, -1,  1}, {1, 1,  1}, {-1, 1,  1}
    };
    constexpr int faces[6][4] = {
        {4, 5, 6, 7}, {1, 0, 3, 2}, {0, 4, 7, 3},
        {5, 1, 2, 6}, {7, 6, 2, 3}, {0, 1, 5, 4}
    };
    constexpr float colors[6][3] = {
        {0.20f, 0.75f, 0.95f}, {0.30f, 0.45f, 0.85f},
        {0.95f, 0.40f, 0.30f}, {0.95f, 0.70f, 0.25f},
        {0.40f, 0.90f, 0.65f}, {0.65f, 0.40f, 0.85f}
    };

    glBegin(GL_QUADS);
    for (int face = 0; face < 6; ++face) {
        glColor3fv(colors[face]);
        for (int vertex : faces[face]) glVertex3fv(vertices[vertex]);
    }
    glEnd();
}

void drawScene(double seconds, int width, int height) {
    glViewport(0, 0, width, height);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    // 遠近法: 手前の物体を大きく、奥の物体を小さく描く。
    const double aspect = static_cast<double>(width) / height;
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    glFrustum(-0.1 * aspect, 0.1 * aspect, -0.1, 0.1, 0.2, 100.0);

    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    glTranslatef(0.0f, -0.3f, -9.0f);
    glRotatef(18.0f, 1.0f, 0.0f, 0.0f);
    glRotatef(-25.0f, 0.0f, 1.0f, 0.0f);

    // 床の格子があると、奥行きと物体の移動がわかりやすい。
    glColor3f(0.22f, 0.29f, 0.38f);
    glBegin(GL_LINES);
    for (int i = -5; i <= 5; ++i) {
        const float p = static_cast<float>(i);
        glVertex3f(p, -2.0f, -5.0f);
        glVertex3f(p, -2.0f,  5.0f);
        glVertex3f(-5.0f, -2.0f, p);
        glVertex3f( 5.0f, -2.0f, p);
    }
    glEnd();

    // 時間から位置と角度を計算するため、描画速度が変わっても動きは一定。
    glPushMatrix();
    glTranslatef(0.0f, 0.45f + 0.55f * static_cast<float>(std::sin(seconds * 1.8)), 0.0f);
    glRotatef(static_cast<float>(std::fmod(seconds * 45.0, 360.0)), 0.0f, 1.0f, 0.0f);
    glRotatef(static_cast<float>(std::fmod(seconds * 27.0, 360.0)), 1.0f, 0.0f, 0.0f);
    drawCube();
    glPopMatrix();
}

} // namespace

int main() {
    Graphics graphics;
    graphics.display = XOpenDisplay(nullptr);
    if (!graphics.display) {
        std::cerr << "Cannot open the X display. Run from a graphical Linux session "
                     "with X11 or XWayland available.\n";
        return 1;
    }

    int attributes[] = {GLX_RGBA, GLX_DOUBLEBUFFER, GLX_DEPTH_SIZE, 24, None};
    XVisualInfo* visual = glXChooseVisual(graphics.display,
                                        DefaultScreen(graphics.display), attributes);
    if (!visual) {
        std::cerr << "No suitable OpenGL/GLX visual found.\n";
        return 1;
    }

    graphics.colormap = XCreateColormap(graphics.display,
        RootWindow(graphics.display, visual->screen), visual->visual, AllocNone);
    XSetWindowAttributes windowAttributes{};
    windowAttributes.colormap = graphics.colormap;
    windowAttributes.event_mask = ExposureMask | KeyPressMask | StructureNotifyMask;
    graphics.window = XCreateWindow(graphics.display,
        RootWindow(graphics.display, visual->screen), 0, 0, 960, 640, 0,
        visual->depth, InputOutput, visual->visual,
        CWColormap | CWEventMask, &windowAttributes);
    graphics.context = glXCreateContext(graphics.display, visual, nullptr, True);
    XFree(visual);
    if (!graphics.context ||
        !glXMakeCurrent(graphics.display, graphics.window, graphics.context)) {
        std::cerr << "Could not create or activate the OpenGL context.\n";
        return 1;
    }

    XStoreName(graphics.display, graphics.window,
               "Moving 3D Cube | Space: pause | R: reset | Esc: quit");
    Atom deleteWindow = XInternAtom(graphics.display, "WM_DELETE_WINDOW", False);
    const Atom wmProtocols = XInternAtom(graphics.display, "WM_PROTOCOLS", False);
    XSetWMProtocols(graphics.display, graphics.window, &deleteWindow, 1);
    XMapWindow(graphics.display, graphics.window);

    glEnable(GL_DEPTH_TEST); // 手前の面で奥の面を隠す。
    glClearColor(0.055f, 0.075f, 0.12f, 1.0f);

    using Clock = std::chrono::steady_clock;
    auto previous = Clock::now();
    double seconds = 0.0;
    int width = 960;
    int height = 640;
    bool running = true;
    bool paused = false;

    while (running) {
        const auto frameStart = Clock::now();
        const double delta = std::chrono::duration<double>(frameStart - previous).count();
        previous = frameStart;
        if (!paused) seconds += delta;

        while (XPending(graphics.display)) {
            XEvent event{};
            XNextEvent(graphics.display, &event);
            if (event.type == ClientMessage && event.xclient.message_type == wmProtocols &&
                event.xclient.format == 32 &&
                static_cast<Atom>(event.xclient.data.l[0]) == deleteWindow) {
                running = false;
            } else if (event.type == ConfigureNotify) {
                width = std::max(1, event.xconfigure.width);
                height = std::max(1, event.xconfigure.height);
            } else if (event.type == KeyPress) {
                const KeySym key = XLookupKeysym(&event.xkey, 0);
                if (key == XK_Escape) running = false;
                if (key == XK_space) paused = !paused;
                if (key == XK_r || key == XK_R) seconds = 0.0;
            }
        }

        if (!running) break;
        drawScene(seconds, width, height);
        glXSwapBuffers(graphics.display, graphics.window);
        // 約60fpsを上限にして、CPUを使い切らないようにする。
        std::this_thread::sleep_until(frameStart + std::chrono::microseconds(16667));
    }
}
