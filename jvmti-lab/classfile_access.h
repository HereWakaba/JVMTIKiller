#pragma once

#include <cstdint>
#include <string>
#include <vector>

struct RenderCallChange {
    std::string method;
    std::string api;
};

bool merge_class_access_flags(const std::vector<std::uint8_t>& baseline,
                              const std::vector<std::uint8_t>& incoming,
                              std::vector<std::uint8_t>& output);

bool neutralize_java_render_calls(const std::vector<std::uint8_t>& input,
                                  std::vector<std::uint8_t>& output,
                                  std::vector<RenderCallChange>& changes);

bool neutralize_java_gui_render_methods(const std::vector<std::uint8_t>& input,
                                        std::vector<std::uint8_t>& output,
                                        std::vector<RenderCallChange>& changes);

bool neutralize_java_player_control_methods(const std::vector<std::uint8_t>& input,
                                            std::vector<std::uint8_t>& output,
                                            std::vector<RenderCallChange>& changes);

bool neutralize_java_damage_event_handlers(const std::vector<std::uint8_t>& input,
                                           std::vector<std::uint8_t>& output,
                                           std::vector<RenderCallChange>& changes);

bool neutralize_java_player_health_overrides(const std::vector<std::uint8_t>& input,
                                             std::vector<std::uint8_t>& output,
                                             std::vector<RenderCallChange>& changes);

bool neutralize_java_screen_narration_guard(const std::vector<std::uint8_t>& input,
                                            std::vector<std::uint8_t>& output,
                                            std::vector<RenderCallChange>& changes);

bool rewrite_java_health_getter_calls(const std::vector<std::uint8_t>& input,
                                      std::vector<std::uint8_t>& output,
                                      std::vector<RenderCallChange>& changes);
