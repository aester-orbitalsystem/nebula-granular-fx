// Linux only. Two faults of JUCE 9.0.7 with several OpenGL windows:
//
// It ends its connection to the graphics driver, eglTerminate, whenever one of them closes. But every window of one
// program shares that connection, so closing one Nebula would freeze the others. The linker sends JUCE's two calls here
// (--wrap, in CMakeLists.txt), and only the last window to close ends the connection.
//
// It draws from several threads through one X11 connection, but in a plugin it leaves it to the host to call
// XInitThreads. With a libX11 older than 1.8 (Ubuntu 22.04), a host that does not call it crashes. So Nebula calls it as
// it loads, before JUCE opens its connection. Newer ones do it by themselves.

#include <EGL/egl.h>
#include <dlfcn.h>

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
[[maybe_unused]] const bool x11TakesThreads = []
{
    // Never closed: the threads' locks must outlive every window.
    if (auto* x11 = dlopen ("libX11.so.6", RTLD_LAZY | RTLD_LOCAL))
        if (auto* start = reinterpret_cast<int (*)()> (dlsym (x11, "XInitThreads")))
            return start() != 0;
    return false;
}();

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
