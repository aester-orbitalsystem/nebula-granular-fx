// Linux only. JUCE 9.0.7 ends its connection to the graphics driver, eglTerminate, whenever an OpenGL window closes. But
// every window of one program shares that connection, so closing one Nebula would freeze the others. The linker sends
// JUCE's two calls here (--wrap, in CMakeLists.txt), and only the last window to close ends the connection.

#include <EGL/egl.h>

#include <map>
#include <mutex>

extern "C"
{
EGLBoolean __real_eglInitialize (EGLDisplay, EGLint*, EGLint*);
EGLBoolean __real_eglTerminate (EGLDisplay);
EGLBoolean __wrap_eglInitialize (EGLDisplay, EGLint*, EGLint*);
EGLBoolean __wrap_eglTerminate (EGLDisplay);
}

namespace
{
struct Users
{
    std::mutex lock;
    std::map<EGLDisplay, int> count;
};

Users& users()
{
    static Users u;
    return u;
}
}

EGLBoolean __wrap_eglInitialize (EGLDisplay display, EGLint* major, EGLint* minor)
{
    const std::lock_guard<std::mutex> l (users().lock);
    const auto done = __real_eglInitialize (display, major, minor);
    if (done != EGL_FALSE)
        ++users().count[display];
    return done;
}

EGLBoolean __wrap_eglTerminate (EGLDisplay display)
{
    const std::lock_guard<std::mutex> l (users().lock);
    const auto found = users().count.find (display);
    if (found != users().count.end() && --found->second > 0)
        return EGL_TRUE;
    if (found != users().count.end())
        users().count.erase (found);
    return __real_eglTerminate (display);
}
