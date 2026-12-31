#include "classfile_access.h"

#include <algorithm>
#include <cstring>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace {

struct ConstantPoolEntry {
    std::uint8_t tag = 0;
    std::string utf8;
    std::uint16_t name_index = 0;
    std::uint16_t class_index = 0;
    std::uint16_t name_and_type_index = 0;
    std::uint16_t descriptor_index = 0;
};

struct MemberInfo {
    std::uint16_t access = 0;
    std::string key;
    std::size_t access_offset = 0;
};

struct InnerClassInfo {
    std::uint16_t access = 0;
    std::string key;
    std::size_t access_offset = 0;
};

struct ParsedClass {
    std::vector<ConstantPoolEntry> constant_pool;
    std::uint16_t class_access = 0;
    std::size_t class_access_offset = 0;
    std::vector<MemberInfo> fields;
    std::vector<MemberInfo> methods;
    std::vector<InnerClassInfo> inner_classes;
};

class Reader {
public:
    Reader(const std::vector<std::uint8_t>& data, std::size_t start)
        : data_(data), position_(start) {}

    bool u1(std::uint8_t& value) {
        if (position_ >= data_.size()) {
            return false;
        }
        value = data_[position_++];
        return true;
    }

    bool u2(std::uint16_t& value) {
        if (position_ + 2 > data_.size()) {
            return false;
        }
        value = static_cast<std::uint16_t>(
            (static_cast<std::uint16_t>(data_[position_]) << 8) |
            data_[position_ + 1]);
        position_ += 2;
        return true;
    }

    bool u4(std::uint32_t& value) {
        if (position_ + 4 > data_.size()) {
            return false;
        }
        value = (static_cast<std::uint32_t>(data_[position_]) << 24) |
                (static_cast<std::uint32_t>(data_[position_ + 1]) << 16) |
                (static_cast<std::uint32_t>(data_[position_ + 2]) << 8) |
                data_[position_ + 3];
        position_ += 4;
        return true;
    }

    bool skip(std::size_t count) {
        if (count > remaining()) {
            return false;
        }
        position_ += count;
        return true;
    }

    const std::vector<std::uint8_t>& buffer() const {
        return data_;
    }

    std::size_t position() const {
        return position_;
    }

    std::size_t remaining() const {
        return data_.size() - position_;
    }

private:
    const std::vector<std::uint8_t>& data_;
    std::size_t position_;
};

std::string utf8(const ParsedClass& parsed, std::uint16_t index) {
    if (index == 0 || index >= parsed.constant_pool.size()) {
        return std::string();
    }
    const ConstantPoolEntry& entry = parsed.constant_pool[index];
    return entry.tag == 1 ? entry.utf8 : std::string();
}

std::string class_name(const ParsedClass& parsed, std::uint16_t index) {
    if (index == 0 || index >= parsed.constant_pool.size()) {
        return std::string();
    }
    const ConstantPoolEntry& entry = parsed.constant_pool[index];
    return entry.tag == 7 ? utf8(parsed, entry.name_index) : std::string();
}

bool parse_constant_pool(Reader& reader, ParsedClass& parsed) {
    std::uint16_t count = 0;
    if (!reader.u2(count) || count == 0) {
        return false;
    }
    parsed.constant_pool.resize(count);
    for (std::uint16_t index = 1; index < count; ++index) {
        ConstantPoolEntry& entry = parsed.constant_pool[index];
        if (!reader.u1(entry.tag)) {
            return false;
        }
        switch (entry.tag) {
            case 1: {
                std::uint16_t length = 0;
                if (!reader.u2(length) || length > reader.remaining()) {
                    return false;
                }
                const std::uint8_t* begin = &reader.buffer()[reader.position()];
                entry.utf8.assign(reinterpret_cast<const char*>(begin), length);
                if (!reader.skip(length)) {
                    return false;
                }
                break;
            }
            case 3:
            case 4:
            case 17:
            case 18:
                if (!reader.skip(4)) {
                    return false;
                }
                break;
            case 9:
            case 10:
            case 11:
                if (!reader.u2(entry.class_index) ||
                    !reader.u2(entry.name_and_type_index)) {
                    return false;
                }
                break;
            case 12:
                if (!reader.u2(entry.name_index) ||
                    !reader.u2(entry.descriptor_index)) {
                    return false;
                }
                break;
            case 5:
            case 6:
                if (!reader.skip(8)) {
                    return false;
                }
                ++index;
                break;
            case 7:
            case 8:
            case 16:
            case 19:
            case 20:
                if (!reader.u2(entry.name_index)) {
                    return false;
                }
                break;
            case 15:
                if (!reader.skip(3)) {
                    return false;
                }
                break;
            default:
                return false;
        }
    }
    return true;
}

bool parse_members(Reader& reader, const ParsedClass& parsed,
                   std::uint16_t count, std::vector<MemberInfo>& output) {
    output.reserve(count);
    for (std::uint16_t index = 0; index < count; ++index) {
        MemberInfo member;
        member.access_offset = reader.position();
        std::uint16_t name_index = 0;
        std::uint16_t descriptor_index = 0;
        std::uint16_t attributes_count = 0;
        if (!reader.u2(member.access) || !reader.u2(name_index) ||
            !reader.u2(descriptor_index) || !reader.u2(attributes_count)) {
            return false;
        }
        std::string name = utf8(parsed, name_index);
        std::string descriptor = utf8(parsed, descriptor_index);
        if (name.empty() || descriptor.empty()) {
            return false;
        }
        member.key = std::move(name) + ":" + std::move(descriptor);
        for (std::uint16_t attribute = 0; attribute < attributes_count; ++attribute) {
            std::uint16_t attribute_name = 0;
            std::uint32_t attribute_length = 0;
            if (!reader.u2(attribute_name) || !reader.u4(attribute_length) ||
                !reader.skip(attribute_length)) {
                return false;
            }
        }
        output.push_back(std::move(member));
    }
    return true;
}

bool parse_class_attributes(Reader& reader, ParsedClass& parsed) {
    std::uint16_t count = 0;
    if (!reader.u2(count)) {
        return false;
    }
    for (std::uint16_t index = 0; index < count; ++index) {
        std::uint16_t name_index = 0;
        std::uint32_t length = 0;
        if (!reader.u2(name_index) || !reader.u4(length) || length > reader.remaining()) {
            return false;
        }
        std::size_t info_start = reader.position();
        if (utf8(parsed, name_index) == "InnerClasses" && length >= 2) {
            Reader inner_reader(reader.buffer(), info_start);
            std::uint16_t inner_count = 0;
            if (!inner_reader.u2(inner_count)) {
                return false;
            }
            for (std::uint16_t inner_index = 0; inner_index < inner_count; ++inner_index) {
                std::uint16_t inner_class = 0;
                std::uint16_t outer_class = 0;
                std::uint16_t inner_name = 0;
                InnerClassInfo inner;
                inner.access_offset = inner_reader.position() + 6;
                if (!inner_reader.u2(inner_class) || !inner_reader.u2(outer_class) ||
                    !inner_reader.u2(inner_name) || !inner_reader.u2(inner.access)) {
                    return false;
                }
                inner.key = class_name(parsed, inner_class);
                if (!inner.key.empty()) {
                    parsed.inner_classes.push_back(std::move(inner));
                }
            }
        }
        if (!reader.skip(length)) {
            return false;
        }
    }
    return true;
}

bool parse_class(const std::vector<std::uint8_t>& data, ParsedClass& parsed) {
    Reader reader(data, 0);
    std::uint32_t magic = 0;
    std::uint16_t minor = 0;
    std::uint16_t major = 0;
    if (!reader.u4(magic) || magic != 0xCAFEBABE ||
        !reader.u2(minor) || !reader.u2(major) ||
        !parse_constant_pool(reader, parsed)) {
        return false;
    }
    parsed.class_access_offset = reader.position();
    if (!reader.u2(parsed.class_access)) {
        return false;
    }
    std::uint16_t this_class = 0;
    std::uint16_t super_class = 0;
    std::uint16_t interfaces_count = 0;
    if (!reader.u2(this_class) || !reader.u2(super_class) ||
        !reader.u2(interfaces_count) || !reader.skip(interfaces_count * 2)) {
        return false;
    }
    std::uint16_t fields_count = 0;
    std::uint16_t methods_count = 0;
    if (!reader.u2(fields_count) ||
        !parse_members(reader, parsed, fields_count, parsed.fields) ||
        !reader.u2(methods_count) ||
        !parse_members(reader, parsed, methods_count, parsed.methods)) {
        return false;
    }
    return parse_class_attributes(reader, parsed);
}

void write_u2(std::vector<std::uint8_t>& output, std::size_t offset,
              std::uint16_t value) {
    if (offset + 2 > output.size()) {
        return;
    }
    output[offset] = static_cast<std::uint8_t>(value >> 8);
    output[offset + 1] = static_cast<std::uint8_t>(value);
}

struct MethodCode {
    std::string name;
    std::string descriptor;
    std::size_t offset = 0;
    std::uint32_t length = 0;
};

bool parse_method_codes(Reader& reader, const ParsedClass& parsed,
                        std::vector<MethodCode>& methods) {
    std::uint16_t fields_count = 0;
    if (!reader.u2(fields_count)) {
        return false;
    }
    for (std::uint16_t field = 0; field < fields_count; ++field) {
        std::uint16_t attributes_count = 0;
        if (!reader.skip(6) || !reader.u2(attributes_count)) {
            return false;
        }
        for (std::uint16_t attribute = 0; attribute < attributes_count; ++attribute) {
            std::uint32_t length = 0;
            if (!reader.skip(2) || !reader.u4(length) || !reader.skip(length)) {
                return false;
            }
        }
    }

    std::uint16_t methods_count = 0;
    if (!reader.u2(methods_count)) {
        return false;
    }
    methods.reserve(methods_count);
    for (std::uint16_t method = 0; method < methods_count; ++method) {
        std::uint16_t name_index = 0;
        std::uint16_t descriptor_index = 0;
        std::uint16_t attributes_count = 0;
        if (!reader.skip(2) || !reader.u2(name_index) ||
            !reader.u2(descriptor_index) || !reader.u2(attributes_count)) {
            return false;
        }
        std::string method_name = utf8(parsed, name_index);
        std::string method_descriptor = utf8(parsed, descriptor_index);
        for (std::uint16_t attribute = 0; attribute < attributes_count; ++attribute) {
            std::uint16_t attribute_name = 0;
            std::uint32_t attribute_length = 0;
            if (!reader.u2(attribute_name) || !reader.u4(attribute_length) ||
                attribute_length > reader.remaining()) {
                return false;
            }
            std::size_t info_start = reader.position();
            if (utf8(parsed, attribute_name) == "Code" && attribute_length >= 10) {
                Reader code_reader(reader.buffer(), info_start);
                std::uint32_t code_length = 0;
                if (!code_reader.skip(4) || !code_reader.u4(code_length) ||
                    code_length > attribute_length - 10) {
                    return false;
                }
                methods.push_back(MethodCode{
                    std::move(method_name), std::move(method_descriptor),
                    info_start + 8, code_length});
            }
            if (!reader.skip(attribute_length)) {
                return false;
            }
        }
    }
    return true;
}

bool parse_method_codes(const std::vector<std::uint8_t>& data,
                        ParsedClass& parsed,
                        std::vector<MethodCode>& methods) {
    Reader reader(data, 0);
    std::uint32_t magic = 0;
    std::uint16_t minor = 0;
    std::uint16_t major = 0;
    std::uint16_t interfaces_count = 0;
    if (!reader.u4(magic) || magic != 0xCAFEBABE ||
        !reader.u2(minor) || !reader.u2(major) ||
        !parse_constant_pool(reader, parsed) || !reader.skip(6) ||
        !reader.u2(interfaces_count) || !reader.skip(interfaces_count * 2)) {
        return false;
    }
    return parse_method_codes(reader, parsed, methods);
}

bool resolve_method(const ParsedClass& parsed, std::uint16_t index,
                    std::string& owner, std::string& name,
                    std::string& descriptor) {
    if (index == 0 || index >= parsed.constant_pool.size()) {
        return false;
    }
    const ConstantPoolEntry& method = parsed.constant_pool[index];
    if ((method.tag != 10 && method.tag != 11) ||
        method.name_and_type_index == 0 ||
        method.name_and_type_index >= parsed.constant_pool.size()) {
        return false;
    }
    const ConstantPoolEntry& name_and_type =
            parsed.constant_pool[method.name_and_type_index];
    if (name_and_type.tag != 12) {
        return false;
    }
    owner = class_name(parsed, method.class_index);
    name = utf8(parsed, name_and_type.name_index);
    descriptor = utf8(parsed, name_and_type.descriptor_index);
    return !owner.empty() && !name.empty() && !descriptor.empty();
}

std::size_t argument_slots(const std::string& descriptor) {
    std::size_t open = descriptor.find('(');
    std::size_t close = descriptor.find(')', open == std::string::npos
            ? 0 : open + 1);
    if (open == std::string::npos || close == std::string::npos) {
        return 0;
    }
    std::size_t slots = 0;
    for (std::size_t index = open + 1; index < close; ++index) {
        char type = descriptor[index];
        if (type == '[') {
            ++slots;
            while (index + 1 < close && descriptor[index + 1] == '[') {
                ++index;
            }
            ++index;
            if (index >= close) {
                return 0;
            }
            if (descriptor[index] == 'L') {
                std::size_t end = descriptor.find(';', index + 1);
                if (end == std::string::npos || end >= close) {
                    return 0;
                }
                index = end;
            }
            continue;
        }
        if (type == 'L') {
            std::size_t end = descriptor.find(';', index + 1);
            if (end == std::string::npos || end >= close) {
                return 0;
            }
            index = end;
            ++slots;
        } else if (type == 'J' || type == 'D') {
            slots += 2;
        } else if (type != 'V') {
            ++slots;
        }
    }
    return slots;
}

bool render_api_for_method(const std::string& owner, const std::string& name,
                           const std::string& descriptor, std::string& api) {
    if (descriptor.empty() || descriptor.back() != 'V' ||
        descriptor.find(')') == std::string::npos) {
        return false;
    }
    if (owner == "com/mojang/blaze3d/systems/RenderSystem" && name == "clear") {
        api = "RenderSystem.clear";
        return true;
    }
    if (owner.find("org/lwjgl/opengl/GL") == 0 && name == "glClear") {
        api = owner + "." + name;
        return true;
    }
    if (owner == "org/lwjgl/glfw/GLFW" && name == "glfwSwapBuffers") {
        api = "GLFW.glfwSwapBuffers";
        return true;
    }
    return false;
}

std::size_t instruction_length(const std::vector<std::uint8_t>& data,
                               std::size_t code_start, std::size_t position) {
    if (position >= data.size()) {
        return false;
    }
    std::uint8_t opcode = data[position];
    auto available = [&](std::size_t count) {
        return count <= data.size() - position - 1;
    };
    switch (opcode) {
        case 0x10:
        case 0x12:
        case 0x15: case 0x16: case 0x17: case 0x18: case 0x19:
        case 0x36: case 0x37: case 0x38: case 0x39: case 0x3a:
        case 0xa9:
        case 0xbc:
            return available(1) ? 2 : 0;
        case 0x11:
            return available(2) ? 3 : 0;
        case 0x13:
        case 0x14:
        case 0x84:
        case 0x99: case 0x9a: case 0x9b: case 0x9c: case 0x9d: case 0x9e:
        case 0x9f: case 0xa0: case 0xa1: case 0xa2: case 0xa3: case 0xa4:
        case 0xa5: case 0xa6: case 0xa7: case 0xa8:
        case 0xb2: case 0xb3: case 0xb4: case 0xb5:
        case 0xb6: case 0xb7: case 0xb8:
        case 0xbb:
        case 0xbd:
        case 0xc0:
        case 0xc1:
        case 0xc6:
        case 0xc7:
            return available(2) ? 3 : 0;
        case 0xb9:
        case 0xba:
        case 0xc5:
            return available(4) ? 5 : 0;
        case 0xc8:
        case 0xc9:
            return available(4) ? 5 : 0;
        case 0xc4: {
            if (!available(1)) {
                return 0;
            }
            std::uint8_t widened = data[position + 1];
            if (widened == 0x84) {
                return available(5) ? 6 : 0;
            }
            return available(3) ? 4 : 0;
        }
        case 0xaa:
        case 0xab: {
            std::size_t next = position + 1;
            while ((next - code_start) % 4 != 0) {
                if (next >= data.size()) {
                    return 0;
                }
                ++next;
            }
            auto read_u4 = [&](std::size_t offset, std::uint32_t& value) {
                if (offset + 4 > data.size()) {
                    return false;
                }
                value = (static_cast<std::uint32_t>(data[offset]) << 24) |
                        (static_cast<std::uint32_t>(data[offset + 1]) << 16) |
                        (static_cast<std::uint32_t>(data[offset + 2]) << 8) |
                        data[offset + 3];
                return true;
            };
            std::uint32_t first = 0;
            std::uint32_t second = 0;
            if (opcode == 0xaa) {
                std::uint32_t low = 0;
                std::uint32_t high = 0;
                if (!read_u4(next, first) || !read_u4(next + 4, low) ||
                    !read_u4(next + 8, high) || high < low) {
                    return 0;
                }
                std::uint64_t count = static_cast<std::uint64_t>(high) - low + 1;
                std::uint64_t end = static_cast<std::uint64_t>(next) + 12 + count * 4;
                return end <= data.size() ? static_cast<std::size_t>(end - position) : 0;
            }
            if (!read_u4(next, first) || !read_u4(next + 4, second)) {
                return 0;
            }
            std::uint64_t end = static_cast<std::uint64_t>(next) + 8 +
                    static_cast<std::uint64_t>(second) * 8;
            return end <= data.size() ? static_cast<std::size_t>(end - position) : 0;
        }
        default:
            return 1;
    }
}

bool contains_bytes(const std::vector<std::uint8_t>& data, const char* text) {
    const auto* pattern = reinterpret_cast<const unsigned char*>(text);
    std::size_t length = std::strlen(text);
    return std::search(data.begin(), data.end(), pattern, pattern + length) != data.end();
}

} // namespace

bool merge_class_access_flags(const std::vector<std::uint8_t>& baseline,
                              const std::vector<std::uint8_t>& incoming,
                              std::vector<std::uint8_t>& output) {
    ParsedClass baseline_class;
    ParsedClass incoming_class;
    if (!parse_class(baseline, baseline_class) || !parse_class(incoming, incoming_class)) {
        return false;
    }

    std::unordered_map<std::string, std::uint16_t> field_access;
    std::unordered_map<std::string, std::uint16_t> method_access;
    std::unordered_map<std::string, std::uint16_t> inner_access;
    for (const MemberInfo& member : incoming_class.fields) {
        field_access[member.key] = member.access;
    }
    for (const MemberInfo& member : incoming_class.methods) {
        method_access[member.key] = member.access;
    }
    for (const InnerClassInfo& inner : incoming_class.inner_classes) {
        inner_access[inner.key] = inner.access;
    }

    output = baseline;
    write_u2(output, baseline_class.class_access_offset, incoming_class.class_access);
    for (const MemberInfo& member : baseline_class.fields) {
        auto found = field_access.find(member.key);
        if (found != field_access.end()) {
            write_u2(output, member.access_offset, found->second);
        }
    }
    for (const MemberInfo& member : baseline_class.methods) {
        auto found = method_access.find(member.key);
        if (found != method_access.end()) {
            write_u2(output, member.access_offset, found->second);
        }
    }
    for (const InnerClassInfo& inner : baseline_class.inner_classes) {
        auto found = inner_access.find(inner.key);
        if (found != inner_access.end()) {
            write_u2(output, inner.access_offset, found->second);
        }
    }
    return true;
}

bool neutralize_java_render_calls(const std::vector<std::uint8_t>& input,
                                  std::vector<std::uint8_t>& output,
                                  std::vector<RenderCallChange>& changes) {
    changes.clear();
    if (!contains_bytes(input, "com/mojang/blaze3d/systems/RenderSystem") &&
        !contains_bytes(input, "org/lwjgl/opengl/GL") &&
        !contains_bytes(input, "org/lwjgl/glfw/GLFW")) {
        return false;
    }

    ParsedClass parsed;
    std::vector<MethodCode> methods;
    if (!parse_method_codes(input, parsed, methods)) {
        return false;
    }

    output = input;
    bool changed = false;
    for (const MethodCode& method : methods) {
        std::size_t end = method.offset + method.length;
        if (method.offset > output.size() || end > output.size()) {
            return false;
        }
        std::size_t position = method.offset;
        while (position < end) {
            std::size_t length = instruction_length(output, method.offset, position);
            if (length == 0 || length > end - position) {
                return false;
            }
            if (output[position] == 0xb8 && length == 3) {
                std::uint16_t method_index = static_cast<std::uint16_t>(
                    (static_cast<std::uint16_t>(output[position + 1]) << 8) |
                    output[position + 2]);
                std::string owner;
                std::string name;
                std::string descriptor;
                std::string api;
                if (resolve_method(parsed, method_index, owner, name, descriptor) &&
                    render_api_for_method(owner, name, descriptor, api)) {
                    std::size_t slots = argument_slots(descriptor);
                    std::vector<std::uint8_t> replacement;
                    while (slots >= 2) {
                        replacement.push_back(0x58);
                        slots -= 2;
                    }
                    if (slots == 1) {
                        replacement.push_back(0x57);
                    }
                    if (!replacement.empty() && replacement.size() <= length) {
                        std::copy(replacement.begin(), replacement.end(),
                                  output.begin() + static_cast<std::ptrdiff_t>(position));
                        std::fill(output.begin() + static_cast<std::ptrdiff_t>(position + replacement.size()),
                                  output.begin() + static_cast<std::ptrdiff_t>(position + length),
                                  0x00);
                        changes.push_back(RenderCallChange{method.name, api});
                        changed = true;
                    }
                }
            }
            position += length;
        }
    }
    return changed;
}

namespace {

template <typename Selector>
bool neutralize_void_methods(const std::vector<std::uint8_t>& input,
                             std::vector<std::uint8_t>& output,
                             std::vector<RenderCallChange>& changes,
                             Selector selector, const char* api) {
    changes.clear();

    Reader reader(input, 0);
    std::uint32_t magic = 0;
    std::uint16_t minor = 0;
    std::uint16_t major = 0;
    ParsedClass parsed;
    if (!reader.u4(magic) || magic != 0xCAFEBABE ||
        !reader.u2(minor) || !reader.u2(major) ||
        !parse_constant_pool(reader, parsed)) {
        return false;
    }
    std::vector<MethodCode> method_codes;
    if (!parse_method_codes(input, parsed, method_codes)) {
        return false;
    }

    output.clear();
    output.reserve(input.size());
    output.insert(output.end(), input.begin(),
                  input.begin() + static_cast<std::ptrdiff_t>(reader.position()));
    auto append_u1 = [&](std::uint8_t value) { output.push_back(value); };
    auto append_u2 = [&](std::uint16_t value) {
        output.push_back(static_cast<std::uint8_t>(value >> 8));
        output.push_back(static_cast<std::uint8_t>(value));
    };
    auto append_u4 = [&](std::uint32_t value) {
        output.push_back(static_cast<std::uint8_t>(value >> 24));
        output.push_back(static_cast<std::uint8_t>(value >> 16));
        output.push_back(static_cast<std::uint8_t>(value >> 8));
        output.push_back(static_cast<std::uint8_t>(value));
    };
    auto append_range = [&](std::size_t start, std::size_t end) {
        if (start > end || end > input.size()) {
            return false;
        }
        output.insert(output.end(),
                      input.begin() + static_cast<std::ptrdiff_t>(start),
                      input.begin() + static_cast<std::ptrdiff_t>(end));
        return true;
    };

    std::size_t header_start = reader.position();
    std::uint16_t class_access = 0;
    std::uint16_t this_class = 0;
    std::uint16_t super_class = 0;
    std::uint16_t interfaces_count = 0;
    if (!reader.u2(class_access) || !reader.u2(this_class) ||
        !reader.u2(super_class) || !reader.u2(interfaces_count)) {
        return false;
    }
    for (std::uint16_t index = 0; index < interfaces_count; ++index) {
        std::uint16_t interface_index = 0;
        if (!reader.u2(interface_index)) {
            return false;
        }
    }
    if (!append_range(header_start, reader.position())) {
        return false;
    }

    std::uint16_t fields_count = 0;
    if (!reader.u2(fields_count)) {
        return false;
    }
    append_u2(fields_count);
    for (std::uint16_t field = 0; field < fields_count; ++field) {
        std::size_t field_start = reader.position();
        std::uint16_t attributes_count = 0;
        if (!reader.skip(6) || !reader.u2(attributes_count)) {
            return false;
        }
        for (std::uint16_t attribute = 0; attribute < attributes_count; ++attribute) {
            std::uint32_t length = 0;
            if (!reader.skip(2) || !reader.u4(length) || !reader.skip(length)) {
                return false;
            }
        }
        if (!append_range(field_start, reader.position())) {
            return false;
        }
    }

    std::uint16_t methods_count = 0;
    if (!reader.u2(methods_count)) {
        return false;
    }
    append_u2(methods_count);
    bool changed = false;
    for (std::uint16_t method = 0; method < methods_count; ++method) {
        std::uint16_t access = 0;
        std::uint16_t name_index = 0;
        std::uint16_t descriptor_index = 0;
        std::uint16_t attributes_count = 0;
        if (!reader.u2(access) || !reader.u2(name_index) ||
            !reader.u2(descriptor_index) || !reader.u2(attributes_count)) {
            return false;
        }
        append_u2(access);
        append_u2(name_index);
        append_u2(descriptor_index);
        append_u2(attributes_count);
        std::string method_name = utf8(parsed, name_index);
        std::string descriptor = utf8(parsed, descriptor_index);
        const MethodCode* method_code = nullptr;
        for (const MethodCode& candidate : method_codes) {
            if (candidate.name == method_name && candidate.descriptor == descriptor) {
                method_code = &candidate;
                break;
            }
        }
        bool neutralize = method_code != nullptr && method_name != "<init>" &&
                !descriptor.empty() && descriptor.back() == 'V' &&
                selector(input, parsed, method_name, descriptor, *method_code);
        for (std::uint16_t attribute = 0; attribute < attributes_count; ++attribute) {
            std::size_t attribute_start = reader.position();
            std::uint16_t attribute_name = 0;
            std::uint32_t attribute_length = 0;
            if (!reader.u2(attribute_name) || !reader.u4(attribute_length) ||
                attribute_length > reader.remaining()) {
                return false;
            }
            std::size_t info_start = reader.position();
            std::size_t attribute_end = info_start + attribute_length;
            if (neutralize && utf8(parsed, attribute_name) == "Code") {
                Reader code_reader(input, info_start);
                std::uint16_t max_stack = 0;
                std::uint16_t max_locals = 0;
                std::uint32_t code_length = 0;
                if (attribute_length < 8 ||
                    !code_reader.u2(max_stack) || !code_reader.u2(max_locals) ||
                    !code_reader.u4(code_length) || code_length > attribute_length - 8) {
                    return false;
                }
                append_u2(attribute_name);
                append_u4(13);
                append_u2(max_stack);
                append_u2(max_locals);
                append_u4(1);
                append_u1(0xb1);
                append_u2(0);
                append_u2(0);
                changes.push_back(RenderCallChange{method_name, api});
                changed = true;
            } else if (!append_range(attribute_start, attribute_end)) {
                return false;
            }
            if (!reader.skip(attribute_length)) {
                return false;
            }
        }
    }
    if (!append_range(reader.position(), input.size())) {
        return false;
    }
    return changed;
}

bool resolve_field(const ParsedClass& parsed, std::uint16_t index,
                   std::string& owner, std::string& name,
                   std::string& descriptor) {
    if (index == 0 || index >= parsed.constant_pool.size()) {
        return false;
    }
    const ConstantPoolEntry& field = parsed.constant_pool[index];
    if (field.tag != 9 || field.name_and_type_index == 0 ||
        field.name_and_type_index >= parsed.constant_pool.size()) {
        return false;
    }
    const ConstantPoolEntry& name_and_type =
            parsed.constant_pool[field.name_and_type_index];
    if (name_and_type.tag != 12) {
        return false;
    }
    owner = class_name(parsed, field.class_index);
    name = utf8(parsed, name_and_type.name_index);
    descriptor = utf8(parsed, name_and_type.descriptor_index);
    return !owner.empty() && !name.empty() && !descriptor.empty();
}

bool is_player_control_reference(const std::string& owner,
                                 const std::string& name) {
    if (owner == "net/minecraft/client/MouseHandler") {
        return name == "releaseMouse" || name == "m_91602_";
    }
    if (owner == "net/minecraft/client/Minecraft") {
        return name == "setScreen" || name == "m_91152_" ||
               name == "forceSetScreen" || name == "m_91346_" ||
               name == "setOverlay" || name == "m_91150_" ||
               name == "f_91074_" || name == "f_91080_";
    }
    if (owner == "net/minecraft/client/gui/screens/Screen") {
        return name == "added" || name == "m_274333_";
    }
    if (owner == "net/minecraft/client/KeyMapping") {
        return name == "releaseAll" || name == "m_90847_";
    }
    if (owner == "net/minecraft/client/multiplayer/MultiPlayerGameMode") {
        return name == "stopDestroyBlock" || name == "m_105276_";
    }
    if (owner == "net/minecraft/client/player/LocalPlayer") {
        return name == "setDeltaMovement" || name == "m_20334_" ||
               name == "setHealth" || name == "m_21153_" ||
               name == "kill" || name == "m_6074_" ||
               name == "m_6469_" || name == "actuallyHurt" || name == "m_6475_" ||
               name == "m_6673_" || name == "m_21275_";
    }
    if (owner == "net/minecraft/client/player/LocalPlayer" ||
        owner == "net/minecraft/server/level/ServerPlayer" ||
        owner == "net/minecraft/world/entity/LivingEntity" ||
        owner == "net/minecraft/world/entity/player/Player" ||
        owner == "net/minecraft/world/entity/Entity") {
        if (name == "setHealth" || name == "m_21153_" ||
            name == "kill" || name == "m_6074_" ||
            name == "m_6469_" || name == "actuallyHurt" || name == "m_6475_" ||
            name == "m_6673_" || name == "m_21275_") {
            return true;
        }
        return name == "f_19840_" || name == "dead" || name == "f_20890_" ||
               name == "deathTime" || name == "f_20919_" ||
               name == "hurtTime" || name == "f_20916_" ||
               name == "invulnerableTime" || name == "f_19802_" ||
               name == "removalReason" || name == "f_146795_" ||
               name == "isAddedToWorld";
    }
    if (owner == "net/minecraft/client/player/Input") {
        return name == "leftImpulse" || name == "f_108566_" ||
               name == "forwardImpulse" || name == "f_108567_" ||
               name == "jumping" || name == "f_108572_" ||
               name == "shiftKeyDown" || name == "f_108573_";
    }
    if (owner == "net/minecraft/world/entity/player/Abilities") {
        return name == "invulnerable" || name == "f_35934_";
    }
    return false;
}

bool method_has_player_control_reference(const std::vector<std::uint8_t>& input,
                                         const ParsedClass& parsed,
                                         const MethodCode& method) {
    std::size_t end = method.offset + method.length;
    if (method.offset > input.size() || end > input.size()) {
        return false;
    }
    std::size_t position = method.offset;
    while (position < end) {
        std::size_t length = instruction_length(input, method.offset, position);
        if (length == 0 || length > end - position) {
            return false;
        }
        std::uint8_t opcode = input[position];
        if (opcode >= 0xb2 && opcode <= 0xb9) {
            std::uint16_t index = static_cast<std::uint16_t>(
                (static_cast<std::uint16_t>(input[position + 1]) << 8) |
                input[position + 2]);
            std::string owner;
            std::string name;
            std::string descriptor;
            if (opcode <= 0xb5) {
                if ((opcode == 0xb3 || opcode == 0xb5) &&
                    resolve_field(parsed, index, owner, name, descriptor) &&
                    is_player_control_reference(owner, name)) {
                    return true;
                }
            } else if (resolve_method(parsed, index, owner, name, descriptor) &&
                       is_player_control_reference(owner, name)) {
                return true;
            }
        }
        position += length;
    }
    return false;
}

bool parse_argument_widths(const std::string& descriptor,
                           std::vector<std::uint8_t>& widths) {
    widths.clear();
    std::size_t open = descriptor.find('(');
    std::size_t close = open == std::string::npos
            ? std::string::npos : descriptor.find(')', open + 1);
    if (open == std::string::npos || close == std::string::npos) {
        return false;
    }
    for (std::size_t index = open + 1; index < close; ++index) {
        char type = descriptor[index];
        std::uint8_t width = 1;
        if (type == '[') {
            while (index + 1 < close && descriptor[index + 1] == '[') {
                ++index;
            }
            ++index;
            if (index >= close) {
                return false;
            }
            if (descriptor[index] == 'L') {
                std::size_t end = descriptor.find(';', index + 1);
                if (end == std::string::npos || end >= close) {
                    return false;
                }
                index = end;
            }
        } else if (type == 'L') {
            std::size_t end = descriptor.find(';', index + 1);
            if (end == std::string::npos || end >= close) {
                return false;
            }
            index = end;
        } else if (type == 'J' || type == 'D') {
            width = 2;
        } else if (type == 'V') {
            return false;
        }
        widths.push_back(width);
    }
    return true;
}

char method_return_type(const std::string& descriptor) {
    std::size_t close = descriptor.find(')');
    if (close == std::string::npos || close + 1 >= descriptor.size()) {
        return '\0';
    }
    char type = descriptor[close + 1];
    return type == 'L' || type == '[' ? 'L' : type;
}

void append_pop_sequence(std::vector<std::uint8_t>& replacement,
                         const std::vector<std::uint8_t>& argument_widths,
                         bool include_receiver) {
    std::vector<std::uint8_t> stack;
    stack.reserve(argument_widths.size() + (include_receiver ? 1 : 0));
    for (auto it = argument_widths.rbegin(); it != argument_widths.rend(); ++it) {
        stack.push_back(*it);
    }
    if (include_receiver) {
        stack.push_back(1);
    }
    std::size_t index = 0;
    while (index < stack.size()) {
        if (stack[index] == 2) {
            replacement.push_back(0x58);
            ++index;
        } else if (index + 1 < stack.size() && stack[index + 1] == 1) {
            replacement.push_back(0x58);
            index += 2;
        } else {
            replacement.push_back(0x57);
            ++index;
        }
    }
}

bool append_default_value(std::vector<std::uint8_t>& replacement, char type) {
    switch (type) {
        case 'Z': case 'B': case 'C': case 'S': case 'I':
            replacement.push_back(0x03);
            return true;
        case 'J':
            replacement.push_back(0x09);
            return true;
        case 'F':
            replacement.push_back(0x0b);
            return true;
        case 'D':
            replacement.push_back(0x0e);
            return true;
        case 'L':
            replacement.push_back(0x01);
            return true;
        default:
            return false;
    }
}

} // namespace

bool neutralize_java_gui_render_methods(const std::vector<std::uint8_t>& input,
                                        std::vector<std::uint8_t>& output,
                                        std::vector<RenderCallChange>& changes) {
    if (!contains_bytes(input, "Lnet/minecraft/client/gui/GuiGraphics;")) {
        return false;
    }
    return neutralize_void_methods(
        input, output, changes,
        [](const std::vector<std::uint8_t>&, const ParsedClass&,
           const std::string&, const std::string& descriptor, const MethodCode&) {
            return descriptor.find("Lnet/minecraft/client/gui/GuiGraphics;") !=
                    std::string::npos;
        },
        "GuiGraphics");
}

bool neutralize_java_player_control_methods(const std::vector<std::uint8_t>& input,
                                            std::vector<std::uint8_t>& output,
                                            std::vector<RenderCallChange>& changes) {
    static const char* markers[] = {
        "releaseMouse", "m_91602_", "setScreen", "m_91152_",
        "forceSetScreen", "m_91346_", "setOverlay", "m_91150_",
        "m_274333_",
        "setHealth", "m_21153_", "kill", "m_6074_", "m_6469_", "actuallyHurt",
        "m_6475_", "m_6673_",
        "m_21275_", "f_19840_", "dead", "f_20890_",
        "deathTime", "f_20919_", "hurtTime", "f_20916_",
        "invulnerableTime", "f_19802_", "removalReason", "f_146795_",
        "isAddedToWorld", "leftImpulse", "f_108566_", "forwardImpulse",
        "f_108567_", "jumping", "f_108572_", "shiftKeyDown", "f_108573_",
        "invulnerable", "f_35934_", "m_20334_", "m_90847_", "m_105276_",
        "f_91074_", "f_91080_"
    };
    bool candidate = false;
    for (const char* marker : markers) {
        if (contains_bytes(input, marker)) {
            candidate = true;
            break;
        }
    }
    if (!candidate) {
        return false;
    }

    ParsedClass parsed;
    std::vector<MethodCode> methods;
    if (!parse_method_codes(input, parsed, methods)) {
        return false;
    }
    output = input;
    bool changed = false;
    for (const MethodCode& method : methods) {
        if (!method_has_player_control_reference(input, parsed, method)) {
            continue;
        }
        std::size_t end = method.offset + method.length;
        std::size_t position = method.offset;
        while (position < end) {
            std::size_t length = instruction_length(output, method.offset, position);
            if (length == 0 || length > end - position) {
                return false;
            }
            std::uint8_t opcode = output[position];
            std::vector<std::uint8_t> replacement;
            std::string api;
            if (opcode == 0xb3 || opcode == 0xb5) {
                std::uint16_t index = static_cast<std::uint16_t>(
                    (static_cast<std::uint16_t>(output[position + 1]) << 8) |
                    output[position + 2]);
                std::string owner;
                std::string name;
                std::string descriptor;
                if (resolve_field(parsed, index, owner, name, descriptor) &&
                    is_player_control_reference(owner, name) && !descriptor.empty()) {
                    std::uint8_t width = descriptor[0] == 'J' || descriptor[0] == 'D'
                            ? 2 : 1;
                    append_pop_sequence(replacement, {width}, opcode == 0xb5);
                    api = owner + "." + name;
                }
            } else if (opcode >= 0xb6 && opcode <= 0xb9) {
                std::uint16_t index = static_cast<std::uint16_t>(
                    (static_cast<std::uint16_t>(output[position + 1]) << 8) |
                    output[position + 2]);
                std::string owner;
                std::string name;
                std::string descriptor;
                if (resolve_method(parsed, index, owner, name, descriptor) &&
                    is_player_control_reference(owner, name)) {
                    std::vector<std::uint8_t> argument_widths;
                    char return_type = method_return_type(descriptor);
                    if (parse_argument_widths(descriptor, argument_widths) &&
                        return_type != '\0') {
                        append_pop_sequence(replacement, argument_widths,
                                            opcode != 0xb8);
                        if (return_type != 'V' &&
                            !append_default_value(replacement, return_type)) {
                            replacement.clear();
                        }
                        api = owner + "." + name;
                    }
                }
            }
            if (!api.empty() && !replacement.empty() &&
                replacement.size() <= length) {
                std::copy(replacement.begin(), replacement.end(),
                          output.begin() + static_cast<std::ptrdiff_t>(position));
                std::fill(output.begin() + static_cast<std::ptrdiff_t>(
                                      position + replacement.size()),
                          output.begin() + static_cast<std::ptrdiff_t>(position + length),
                          0x00);
                changes.push_back(RenderCallChange{method.name, api});
                changed = true;
            }
            position += length;
        }
    }
    return changed;
}

bool neutralize_java_damage_event_handlers(const std::vector<std::uint8_t>& input,
                                           std::vector<std::uint8_t>& output,
                                           std::vector<RenderCallChange>& changes) {
    static const char* event_markers[] = {
        "Lnet/minecraftforge/event/entity/living/LivingAttackEvent;",
        "Lnet/minecraftforge/event/entity/living/LivingHurtEvent;",
        "Lnet/minecraftforge/event/entity/living/LivingDeathEvent;",
        "Lnet/minecraftforge/event/entity/EntityDeathEvent;"
    };
    if (!contains_bytes(input, "net/minecraftforge/eventbus/api/SubscribeEvent")) {
        return false;
    }
    bool candidate = false;
    for (const char* marker : event_markers) {
        if (contains_bytes(input, marker)) {
            candidate = true;
            break;
        }
    }
    if (!candidate) {
        return false;
    }
    return neutralize_void_methods(
        input, output, changes,
        [&](const std::vector<std::uint8_t>&, const ParsedClass&,
            const std::string&, const std::string& descriptor, const MethodCode&) {
            for (const char* marker : event_markers) {
                if (descriptor.find(marker) != std::string::npos) {
                    return true;
                }
            }
            return false;
        },
        "ForgeDamageEvent");
}

bool neutralize_java_player_health_overrides(const std::vector<std::uint8_t>& input,
                                             std::vector<std::uint8_t>& output,
                                             std::vector<RenderCallChange>& changes) {
    changes.clear();
    if (!contains_bytes(input, "net/minecraft/client/player/LocalPlayer") &&
        !contains_bytes(input, "net/minecraft/server/level/ServerPlayer")) {
        return false;
    }

    Reader reader(input, 0);
    std::uint32_t magic = 0;
    std::uint16_t minor = 0;
    std::uint16_t major = 0;
    ParsedClass parsed;
    if (!reader.u4(magic) || magic != 0xCAFEBABE ||
        !reader.u2(minor) || !reader.u2(major) ||
        !parse_constant_pool(reader, parsed)) {
        return false;
    }

    std::size_t header_start = reader.position();
    std::uint16_t class_access = 0;
    std::uint16_t this_class = 0;
    std::uint16_t super_class = 0;
    std::uint16_t interfaces_count = 0;
    if (!reader.u2(class_access) || !reader.u2(this_class) ||
        !reader.u2(super_class) || !reader.u2(interfaces_count)) {
        return false;
    }
    std::string super_name = class_name(parsed, super_class);
    if (super_name != "net/minecraft/client/player/LocalPlayer" &&
        super_name != "net/minecraft/server/level/ServerPlayer") {
        return false;
    }
    if (!reader.skip(static_cast<std::size_t>(interfaces_count) * 2)) {
        return false;
    }

    output.clear();
    output.reserve(input.size());
    auto append_range = [&](std::size_t start, std::size_t end) {
        if (start > end || end > input.size()) {
            return false;
        }
        output.insert(output.end(),
                      input.begin() + static_cast<std::ptrdiff_t>(start),
                      input.begin() + static_cast<std::ptrdiff_t>(end));
        return true;
    };
    if (!append_range(0, header_start) ||
        !append_range(header_start, reader.position())) {
        return false;
    }

    std::uint16_t fields_count = 0;
    if (!reader.u2(fields_count)) {
        return false;
    }
    output.push_back(static_cast<std::uint8_t>(fields_count >> 8));
    output.push_back(static_cast<std::uint8_t>(fields_count));
    for (std::uint16_t field = 0; field < fields_count; ++field) {
        std::size_t field_start = reader.position();
        std::uint16_t attributes_count = 0;
        if (!reader.skip(6) || !reader.u2(attributes_count)) {
            return false;
        }
        for (std::uint16_t attribute = 0; attribute < attributes_count; ++attribute) {
            std::uint32_t length = 0;
            if (!reader.skip(2) || !reader.u4(length) || !reader.skip(length)) {
                return false;
            }
        }
        if (!append_range(field_start, reader.position())) {
            return false;
        }
    }

    std::uint16_t methods_count = 0;
    if (!reader.u2(methods_count)) {
        return false;
    }
    std::size_t methods_count_offset = output.size();
    output.push_back(0);
    output.push_back(0);
    std::uint16_t retained = 0;
    for (std::uint16_t method = 0; method < methods_count; ++method) {
        std::size_t method_start = reader.position();
        std::uint16_t access = 0;
        std::uint16_t name_index = 0;
        std::uint16_t descriptor_index = 0;
        std::uint16_t attributes_count = 0;
        if (!reader.u2(access) || !reader.u2(name_index) ||
            !reader.u2(descriptor_index) || !reader.u2(attributes_count)) {
            return false;
        }
        std::string name = utf8(parsed, name_index);
        std::string descriptor = utf8(parsed, descriptor_index);
        bool health_override =
                (access & (0x0001 | 0x0004)) != 0 &&
                ((name == "getHealth" || name == "m_21223_") && descriptor == "()F" ||
                 (name == "getMaxHealth" || name == "m_21233_") && descriptor == "()F" ||
                 (name == "isAlive" || name == "m_6084_") && descriptor == "()Z" ||
                 (name == "isDeadOrDying" || name == "m_21224_") && descriptor == "()Z" ||
                 (name == "shouldShowDeathScreen" || name == "m_108632_") &&
                     descriptor == "()Z" ||
                 (name == "setHealth" || name == "m_21153_") && descriptor == "(F)V" ||
                 name == "m_6469_" &&
                     descriptor == "(Lnet/minecraft/world/damagesource/DamageSource;F)Z" ||
                 (name == "actuallyHurt" || name == "m_6475_") &&
                     descriptor == "(Lnet/minecraft/world/damagesource/DamageSource;F)V" ||
                 name == "m_6673_" &&
                     descriptor == "(Lnet/minecraft/world/damagesource/DamageSource;)Z" ||
                 name == "m_21275_" &&
                     descriptor == "(Lnet/minecraft/world/damagesource/DamageSource;)Z" ||
                 name == "m_6074_" && descriptor == "()V");
        for (std::uint16_t attribute = 0; attribute < attributes_count; ++attribute) {
            std::uint32_t length = 0;
            if (!reader.skip(2) || !reader.u4(length) || !reader.skip(length)) {
                return false;
            }
        }
        if (health_override) {
            changes.push_back(RenderCallChange{name, "PlayerHealth"});
            continue;
        }
        if (!append_range(method_start, reader.position())) {
            return false;
        }
        ++retained;
    }
    write_u2(output, methods_count_offset, retained);
    if (!append_range(reader.position(), input.size())) {
        return false;
    }
    return !changes.empty();
}

bool neutralize_java_screen_narration_guard(const std::vector<std::uint8_t>& input,
                                            std::vector<std::uint8_t>& output,
                                            std::vector<RenderCallChange>& changes) {
    changes.clear();

    Reader reader(input, 0);
    std::uint32_t magic = 0;
    std::uint16_t minor = 0;
    std::uint16_t major = 0;
    ParsedClass parsed;
    if (!reader.u4(magic) || magic != 0xCAFEBABE ||
        !reader.u2(minor) || !reader.u2(major) ||
        !parse_constant_pool(reader, parsed)) {
        return false;
    }
    std::uint16_t class_access = 0;
    std::uint16_t this_class = 0;
    std::uint16_t super_class = 0;
    std::uint16_t interfaces_count = 0;
    if (!reader.u2(class_access) || !reader.u2(this_class) ||
        !reader.u2(super_class) || !reader.u2(interfaces_count) ||
        class_name(parsed, this_class) != "net/minecraft/client/gui/screens/Screen" ||
        !reader.skip(static_cast<std::size_t>(interfaces_count) * 2)) {
        return false;
    }

    std::uint16_t minecraft_field = 0;
    std::uint16_t narrator_method = 0;
    std::uint16_t narrator_active_method = 0;
    std::uint16_t stack_map_table = 0;
    for (std::uint16_t index = 1; index < parsed.constant_pool.size(); ++index) {
        const ConstantPoolEntry& entry = parsed.constant_pool[index];
        if (entry.tag == 1 && entry.utf8 == "StackMapTable") {
            stack_map_table = index;
        }
        std::string owner;
        std::string name;
        std::string descriptor;
        if (entry.tag == 9 &&
            resolve_field(parsed, index, owner, name, descriptor) &&
            owner == "net/minecraft/client/gui/screens/Screen" &&
            name == "f_96541_" &&
            descriptor == "Lnet/minecraft/client/Minecraft;") {
            minecraft_field = index;
        }
        if ((entry.tag == 10 || entry.tag == 11) &&
            resolve_method(parsed, index, owner, name, descriptor)) {
            if (owner == "net/minecraft/client/Minecraft" &&
                name == "m_240477_" &&
                descriptor == "()Lnet/minecraft/client/GameNarrator;") {
                narrator_method = index;
            } else if (owner == "net/minecraft/client/GameNarrator" &&
                       name == "m_93316_" && descriptor == "()Z") {
                narrator_active_method = index;
            }
        }
    }
    if (minecraft_field == 0 || narrator_method == 0 ||
        narrator_active_method == 0 || stack_map_table == 0) {
        return false;
    }

    std::uint16_t fields_count = 0;
    if (!reader.u2(fields_count)) {
        return false;
    }
    for (std::uint16_t field = 0; field < fields_count; ++field) {
        std::uint16_t attributes_count = 0;
        if (!reader.skip(6) || !reader.u2(attributes_count)) {
            return false;
        }
        for (std::uint16_t attribute = 0; attribute < attributes_count; ++attribute) {
            std::uint32_t length = 0;
            if (!reader.skip(2) || !reader.u4(length) ||
                length > reader.remaining() || !reader.skip(length)) {
                return false;
            }
        }
    }

    std::uint16_t methods_count = 0;
    if (!reader.u2(methods_count)) {
        return false;
    }
    bool found = false;
    std::size_t code_attribute_start = 0;
    std::size_t code_attribute_end = 0;
    std::uint16_t code_attribute_name = 0;
    for (std::uint16_t method = 0; method < methods_count; ++method) {
        std::uint16_t access = 0;
        std::uint16_t name_index = 0;
        std::uint16_t descriptor_index = 0;
        std::uint16_t attributes_count = 0;
        if (!reader.u2(access) || !reader.u2(name_index) ||
            !reader.u2(descriptor_index) || !reader.u2(attributes_count)) {
            return false;
        }
        bool target = (access & 0x0008) == 0 &&
                utf8(parsed, name_index) == "m_169419_" &&
                utf8(parsed, descriptor_index) == "()Z";
        for (std::uint16_t attribute = 0; attribute < attributes_count; ++attribute) {
            std::size_t attribute_start = reader.position();
            std::uint16_t attribute_name = 0;
            std::uint32_t attribute_length = 0;
            if (!reader.u2(attribute_name) || !reader.u4(attribute_length) ||
                attribute_length > reader.remaining()) {
                return false;
            }
            std::size_t info_start = reader.position();
            std::size_t attribute_end = info_start + attribute_length;
            if (target && utf8(parsed, attribute_name) == "Code") {
                if (found || attribute_length < 12) {
                    return false;
                }
                Reader code_reader(input, info_start);
                std::uint32_t code_length = 0;
                if (!code_reader.skip(4) || !code_reader.u4(code_length) ||
                    code_length > attribute_length - 12) {
                    return false;
                }
                found = true;
                code_attribute_start = attribute_start;
                code_attribute_end = attribute_end;
                code_attribute_name = attribute_name;
            }
            if (!reader.skip(attribute_length)) {
                return false;
            }
        }
    }
    if (!found || !parse_class_attributes(reader, parsed)) {
        return false;
    }

    std::vector<std::uint8_t> replacement;
    auto append_u1 = [&](std::uint8_t value) { replacement.push_back(value); };
    auto append_u2 = [&](std::uint16_t value) {
        replacement.push_back(static_cast<std::uint8_t>(value >> 8));
        replacement.push_back(static_cast<std::uint8_t>(value));
    };
    auto append_u4 = [&](std::uint32_t value) {
        replacement.push_back(static_cast<std::uint8_t>(value >> 24));
        replacement.push_back(static_cast<std::uint8_t>(value >> 16));
        replacement.push_back(static_cast<std::uint8_t>(value >> 8));
        replacement.push_back(static_cast<std::uint8_t>(value));
    };

    append_u2(code_attribute_name);
    append_u4(43);
    append_u2(1);
    append_u2(1);
    append_u4(20);
    append_u1(0x2a);
    append_u1(0xb4);
    append_u2(minecraft_field);
    append_u1(0xc7);
    append_u2(5);
    append_u1(0x03);
    append_u1(0xac);
    append_u1(0x2a);
    append_u1(0xb4);
    append_u2(minecraft_field);
    append_u1(0xb6);
    append_u2(narrator_method);
    append_u1(0xb6);
    append_u2(narrator_active_method);
    append_u1(0xac);
    append_u2(0);
    append_u2(1);
    append_u2(stack_map_table);
    append_u4(5);
    append_u2(1);
    append_u1(251);
    append_u2(9);

    output = input;
    output.erase(output.begin() + static_cast<std::ptrdiff_t>(code_attribute_start),
                 output.begin() + static_cast<std::ptrdiff_t>(code_attribute_end));
    output.insert(output.begin() + static_cast<std::ptrdiff_t>(code_attribute_start),
                  replacement.begin(), replacement.end());
    changes.push_back(RenderCallChange{"m_169419_", "ScreenNarrationNullGuard"});
    return true;
}

// Route every direct health getter call through one non-virtual helper on
// LivingEntity.  The helper invokes the base implementation for players and
// preserves ordinary virtual dispatch for every other receiver.  Call sites
// only need a constant-pool method reference; the instruction keeps the same
// length and stack shape (receiver -> float), so branch offsets and stack map
// frames stay valid.
bool rewrite_java_health_getter_calls(const std::vector<std::uint8_t>& input,
                                      std::vector<std::uint8_t>& output,
                                      std::vector<RenderCallChange>& changes) {
    changes.clear();
    static const std::string helper_owner =
            "net/minecraft/world/entity/LivingEntity";
    static const std::string helper_name = "jvmtikiller$getHealth";
    static const std::string helper_descriptor = "(Ljava/lang/Object;)F";
    if (input.size() < 10 || input[0] != 0xCA || input[1] != 0xFE ||
        input[2] != 0xBA || input[3] != 0xBE) {
        return false;
    }
    {
        auto contains = [&](const char* text) {
            const auto* pattern =
                    reinterpret_cast<const std::uint8_t*>(text);
            return std::search(input.begin(), input.end(), pattern,
                               pattern + std::strlen(text)) != input.end();
        };
        if (!contains("m_21223_") && !contains("getHealth") &&
            !contains("LivingEntity")) {
            return false;
        }
    }
    Reader reader(input, 0);
    std::uint32_t magic = 0;
    std::uint16_t minor = 0;
    std::uint16_t major = 0;
    ParsedClass parsed;
    if (!reader.u4(magic) || magic != 0xCAFEBABE ||
        !reader.u2(minor) || !reader.u2(major) ||
        !parse_constant_pool(reader, parsed)) {
        return false;
    }
    const std::size_t cp_end = reader.position();
    std::uint16_t class_access = 0;
    std::uint16_t this_class = 0;
    std::uint16_t super_class = 0;
    std::uint16_t interfaces_count = 0;
    if (!reader.u2(class_access) || !reader.u2(this_class) ||
        !reader.u2(super_class) || !reader.u2(interfaces_count)) {
        return false;
    }
    const std::string this_name = class_name(parsed, this_class);
    const bool is_living_entity = this_name == helper_owner;
    if (!reader.skip(static_cast<std::size_t>(interfaces_count) * 2)) {
        return false;
    }
    std::uint16_t fields_count = 0;
    if (!reader.u2(fields_count)) {
        return false;
    }
    for (std::uint16_t field = 0; field < fields_count; ++field) {
        std::uint16_t attributes_count = 0;
        if (!reader.skip(6) || !reader.u2(attributes_count)) {
            return false;
        }
        for (std::uint16_t attribute = 0; attribute < attributes_count; ++attribute) {
            std::uint32_t length = 0;
            if (!reader.skip(2) || !reader.u4(length) || !reader.skip(length)) {
                return false;
            }
        }
    }
    const std::size_t methods_count_offset = reader.position();
    std::uint16_t methods_count = 0;
    if (!reader.u2(methods_count)) {
        return false;
    }
    struct MethodInfo {
        std::string name;
        std::string descriptor;
    };
    struct CodeRange {
        std::string method;
        std::size_t start = 0;
        std::uint32_t length = 0;
    };
    std::vector<MethodInfo> method_infos;
    std::vector<CodeRange> code_ranges;
    method_infos.reserve(methods_count);
    for (std::uint16_t method = 0; method < methods_count; ++method) {
        std::uint16_t access = 0;
        std::uint16_t name_index = 0;
        std::uint16_t descriptor_index = 0;
        std::uint16_t attributes_count = 0;
        if (!reader.u2(access) || !reader.u2(name_index) ||
            !reader.u2(descriptor_index) || !reader.u2(attributes_count)) {
            return false;
        }
        std::string method_name = utf8(parsed, name_index);
        std::string method_descriptor = utf8(parsed, descriptor_index);
        method_infos.push_back(MethodInfo{method_name, method_descriptor});
        for (std::uint16_t attribute = 0; attribute < attributes_count; ++attribute) {
            std::uint16_t attribute_name = 0;
            std::uint32_t attribute_length = 0;
            if (!reader.u2(attribute_name) || !reader.u4(attribute_length)) {
                return false;
            }
            const std::size_t info_start = reader.position();
            if (utf8(parsed, attribute_name) == "Code" && attribute_length >= 10) {
                Reader code_reader(input, info_start);
                std::uint32_t code_length = 0;
                if (!code_reader.skip(4) || !code_reader.u4(code_length) ||
                    code_length > attribute_length - 10) {
                    return false;
                }
                code_ranges.push_back(CodeRange{
                        method_name, info_start + 8, code_length});
            }
            if (!reader.skip(attribute_length)) {
                return false;
            }
        }
    }
    const std::size_t methods_end = reader.position();
    bool helper_exists = false;
    for (const MethodInfo& method : method_infos) {
        if (method.name == helper_name &&
            method.descriptor == helper_descriptor) {
            helper_exists = true;
            break;
        }
    }
    struct CallSite {
        std::size_t position = 0;
        std::string method;
    };
    std::vector<CallSite> calls;
    for (const CodeRange& code : code_ranges) {
        std::size_t position = code.start;
        const std::size_t end = code.start + code.length;
        while (position < end) {
            const std::size_t length = instruction_length(input, code.start, position);
            if (length == 0 || length > end - position) {
                return false;
            }
            if (input[position] == 0xb6 && length == 3) {
                const std::uint16_t index = static_cast<std::uint16_t>(
                        (static_cast<std::uint16_t>(input[position + 1]) << 8) |
                        input[position + 2]);
                std::string owner;
                std::string name;
                std::string descriptor;
                if (resolve_method(parsed, index, owner, name, descriptor) &&
                    descriptor == "()F" &&
                    (name == "m_21223_" ||
                     (name == "getHealth" && owner.rfind("net/minecraft/", 0) == 0))) {
                    calls.push_back(CallSite{position, code.method});
                }
            }
            position += length;
        }
    }
    const bool add_helper_method = is_living_entity && !helper_exists;
    if (calls.empty() && !add_helper_method) {
        return false;
    }

    std::vector<std::uint8_t> new_cp;
    std::uint32_t next_index =
            static_cast<std::uint32_t>(parsed.constant_pool.size());
    auto append_u2_local = [&](std::uint16_t value) {
        new_cp.push_back(static_cast<std::uint8_t>(value >> 8));
        new_cp.push_back(static_cast<std::uint8_t>(value));
    };
    auto find_utf8 = [&](const std::string& value) -> std::uint16_t {
        for (std::uint32_t index = 1;
             index < parsed.constant_pool.size(); ++index) {
            const ConstantPoolEntry& entry = parsed.constant_pool[index];
            if (entry.tag == 1 && entry.utf8 == value) {
                return static_cast<std::uint16_t>(index);
            }
        }
        return 0;
    };
    auto find_class = [&](std::uint16_t name_index) -> std::uint16_t {
        for (std::uint32_t index = 1;
             index < parsed.constant_pool.size(); ++index) {
            const ConstantPoolEntry& entry = parsed.constant_pool[index];
            if (entry.tag == 7 && entry.name_index == name_index) {
                return static_cast<std::uint16_t>(index);
            }
        }
        return 0;
    };
    auto find_name_and_type = [&](std::uint16_t name_index,
                                  std::uint16_t descriptor_index) -> std::uint16_t {
        for (std::uint32_t index = 1;
             index < parsed.constant_pool.size(); ++index) {
            const ConstantPoolEntry& entry = parsed.constant_pool[index];
            if (entry.tag == 12 && entry.name_index == name_index &&
                entry.descriptor_index == descriptor_index) {
                return static_cast<std::uint16_t>(index);
            }
        }
        return 0;
    };
    auto find_methodref = [&](std::uint16_t class_index,
                              std::uint16_t name_and_type_index) -> std::uint16_t {
        for (std::uint32_t index = 1;
             index < parsed.constant_pool.size(); ++index) {
            const ConstantPoolEntry& entry = parsed.constant_pool[index];
            if (entry.tag == 10 && entry.class_index == class_index &&
                entry.name_and_type_index == name_and_type_index) {
                return static_cast<std::uint16_t>(index);
            }
        }
        return 0;
    };
    auto append_utf8 = [&](const std::string& value) -> std::uint16_t {
        const std::uint16_t existing = find_utf8(value);
        if (existing != 0) {
            return existing;
        }
        if (next_index >= 0xFFFF || value.size() > 0xFFFF) {
            return 0;
        }
        const std::uint16_t index = static_cast<std::uint16_t>(next_index++);
        new_cp.push_back(0x01);
        append_u2_local(static_cast<std::uint16_t>(value.size()));
        new_cp.insert(new_cp.end(), value.begin(), value.end());
        return index;
    };
    auto append_class = [&](std::uint16_t name_index) -> std::uint16_t {
        const std::uint16_t existing = find_class(name_index);
        if (existing != 0) {
            return existing;
        }
        if (next_index >= 0xFFFF) {
            return 0;
        }
        const std::uint16_t index = static_cast<std::uint16_t>(next_index++);
        new_cp.push_back(0x07);
        append_u2_local(name_index);
        return index;
    };
    auto append_name_and_type = [&](std::uint16_t name_index,
                                    std::uint16_t descriptor_index) -> std::uint16_t {
        const std::uint16_t existing =
                find_name_and_type(name_index, descriptor_index);
        if (existing != 0) {
            return existing;
        }
        if (next_index >= 0xFFFF) {
            return 0;
        }
        const std::uint16_t index = static_cast<std::uint16_t>(next_index++);
        new_cp.push_back(0x0C);
        append_u2_local(name_index);
        append_u2_local(descriptor_index);
        return index;
    };
    auto append_methodref = [&](std::uint16_t class_index,
                                std::uint16_t name_and_type_index) -> std::uint16_t {
        const std::uint16_t existing =
                find_methodref(class_index, name_and_type_index);
        if (existing != 0) {
            return existing;
        }
        if (next_index >= 0xFFFF) {
            return 0;
        }
        const std::uint16_t index = static_cast<std::uint16_t>(next_index++);
        new_cp.push_back(0x0A);
        append_u2_local(class_index);
        append_u2_local(name_and_type_index);
        return index;
    };

    const std::uint16_t helper_name_index = append_utf8(helper_name);
    const std::uint16_t helper_descriptor_index = append_utf8(helper_descriptor);
    if (helper_name_index == 0 || helper_descriptor_index == 0) {
        return false;
    }
    std::uint16_t helper_methodref = 0;
    if (!calls.empty()) {
        const std::uint16_t owner_utf8 = append_utf8(helper_owner);
        if (owner_utf8 == 0) {
            return false;
        }
        const std::uint16_t owner_class = append_class(owner_utf8);
        const std::uint16_t name_and_type =
                append_name_and_type(helper_name_index, helper_descriptor_index);
        if (owner_class == 0 || name_and_type == 0) {
            return false;
        }
        helper_methodref = append_methodref(owner_class, name_and_type);
        if (helper_methodref == 0) {
            return false;
        }
    }

    std::vector<std::uint8_t> modified = input;
    for (const CallSite& call : calls) {
        modified[call.position] = 0xB8;
        modified[call.position + 1] = static_cast<std::uint8_t>(helper_methodref >> 8);
        modified[call.position + 2] = static_cast<std::uint8_t>(helper_methodref);
    }
    const std::uint32_t new_cp_count = next_index;
    const std::uint32_t new_methods_count =
            static_cast<std::uint32_t>(methods_count) +
            (add_helper_method ? 1 : 0);
    if (new_cp_count > 0xFFFF || new_methods_count > 0xFFFF) {
        return false;
    }
    std::vector<std::uint8_t> result;
    result.reserve(input.size() + new_cp.size() + 8);
    auto append_result = [&](const std::vector<std::uint8_t>& source,
                             std::size_t begin, std::size_t end) {
        result.insert(result.end(),
                      source.begin() + static_cast<std::ptrdiff_t>(begin),
                      source.begin() + static_cast<std::ptrdiff_t>(end));
    };
    append_result(modified, 0, 8);
    result.push_back(static_cast<std::uint8_t>(new_cp_count >> 8));
    result.push_back(static_cast<std::uint8_t>(new_cp_count));
    append_result(modified, 10, cp_end);
    result.insert(result.end(), new_cp.begin(), new_cp.end());
    append_result(modified, cp_end, methods_count_offset);
    result.push_back(static_cast<std::uint8_t>(new_methods_count >> 8));
    result.push_back(static_cast<std::uint8_t>(new_methods_count));
    append_result(modified, methods_count_offset + 2, methods_end);
    if (add_helper_method) {
        result.push_back(0x01);
        result.push_back(0x09);
        result.push_back(static_cast<std::uint8_t>(helper_name_index >> 8));
        result.push_back(static_cast<std::uint8_t>(helper_name_index));
        result.push_back(static_cast<std::uint8_t>(helper_descriptor_index >> 8));
        result.push_back(static_cast<std::uint8_t>(helper_descriptor_index));
        result.push_back(0x00);
        result.push_back(0x00);
    }
    append_result(modified, methods_end, modified.size());
    output = std::move(result);
    for (const CallSite& call : calls) {
        changes.push_back(RenderCallChange{call.method, "LivingEntity.getHealth"});
    }
    if (add_helper_method && calls.empty()) {
        changes.push_back(RenderCallChange{"<helper>", "LivingEntity.getHealth"});
    }
    return true;
}
