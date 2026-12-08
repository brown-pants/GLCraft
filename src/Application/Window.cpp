#include "Window.h"
#include <stdexcept>

Window::Window(int width, int height, const char* title)
{
    if (!glfwInit()) throw std::runtime_error("Failed to initialize GLFW");
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GLFW_TRUE);
    m_window = glfwCreateWindow(width, height, title, NULL, NULL);
    if (m_window == NULL)
    {
        glfwTerminate();
        throw std::runtime_error("Failed to create an OpenGL 3.3 window");
    }
    glfwMakeContextCurrent(m_window);
    if (!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress) || !GLAD_GL_VERSION_3_3)
    {
        glfwDestroyWindow(m_window);
        glfwTerminate();
        throw std::runtime_error("Failed to initialize OpenGL 3.3");
    }
    glfwSwapInterval(1);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glViewport(0, 0, width, height);
    glfwSetWindowUserPointer(m_window, &m_events);
}

Window::~Window()
{
    glfwTerminate();
}

void Window::hide()
{
    glfwHideWindow(m_window);
}

void Window::show()
{
    glfwShowWindow(m_window);
}

void Window::close()
{
    glfwSetWindowShouldClose(m_window, 1);
}

int Window::width()
{
    int width;
    glfwGetWindowSize(m_window, &width, NULL);
    return width;
}

int Window::height()
{
    int height;
    glfwGetWindowSize(m_window, NULL, &height);
    return height;
}

void Window::update() const
{
    glfwSwapBuffers(m_window);
    glfwPollEvents();
}
bool Window::shouldClose() const
{
    return glfwWindowShouldClose(m_window);
}

void Window::setMouseMoveEvent(const std::function<void(double, double)>& f)
{
    m_events.mouseMove = f;
    glfwSetCursorPosCallback(m_window, [](GLFWwindow* window, double xposIn, double yposIn) {
        ((Events*)glfwGetWindowUserPointer(window))->mouseMove(xposIn, yposIn);
    });
}

void Window::setWindowResizeEvent(const std::function<void(int, int)>& f)
{
    m_events.windowResize = f;
    glfwSetFramebufferSizeCallback(m_window, [](GLFWwindow* window, int width, int height) {
        ((Events*)glfwGetWindowUserPointer(window))->windowResize(width, height);
        glViewport(0, 0, width, height);
    });
}

void Window::setMousePressEvent(const std::function<void(int, int)>& f)
{
    m_events.mousePress = f;
    glfwSetMouseButtonCallback(m_window, [](GLFWwindow* window, int button, int action, int mods) {
        ((Events*)glfwGetWindowUserPointer(window))->mousePress(button, action);
        });
}

void Window::setScrollEvent(const std::function<void(double, double)>& f)
{
    m_events.scrollWheel = f;
    glfwSetScrollCallback(m_window, [](GLFWwindow* window, double xpos, double ypos){
        ((Events*)glfwGetWindowUserPointer(window))->scrollWheel(xpos, ypos);
    });
}
