#pragma once

#include <optional>

namespace Kawai::Demo
{
struct Foreground
{
    bool m_visible = false;
    bool m_minimized = false;
    bool m_cloaked = false;
    bool m_shell = false;
    bool m_tool = false;
    bool m_fullscreen = false;

    bool operator==(const Foreground&) const = default;
};

struct Border
{
    unsigned m_rgb;
    int m_width;
};

// Run only the embedded, trusted plugin on the fixture's message thread.
class Policy
{
  public:
    Policy();
    ~Policy();
    Policy(const Policy&) = delete;
    Policy& operator=(const Policy&) = delete;

    [[nodiscard]] std::optional<Border> resolveBorder(const Foreground& foreground) const;

  private:
    void* m_runtime = nullptr;
    void* m_resolver = nullptr;
};
} // namespace Kawai::Demo
