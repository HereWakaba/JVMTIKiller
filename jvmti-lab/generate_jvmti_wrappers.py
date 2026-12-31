import re
import sys
from pathlib import Path

manual = {
    "RetransformClasses": ("hooked_retransform", "original_retransform"),
    "RedefineClasses": ("hooked_redefine", "original_redefine"),
    "AddCapabilities": ("hooked_add_capabilities", "original_add_capabilities"),
    "GetCapabilities": ("hooked_get_capabilities", "original_get_capabilities"),
    "SetEventCallbacks": ("hooked_set_callbacks", "original_set_callbacks"),
    "SetEventNotificationMode": ("hooked_set_event_mode", "original_set_event_mode"),
    "GenerateEvents": ("hooked_generate_events", "original_generate_events"),
    "DisposeEnvironment": ("hooked_dispose", "original_dispose"),
}

header = Path(sys.argv[1]).read_text(encoding="utf-8")
start = header.index("typedef struct jvmtiInterface_1_ {")
end = header.index("} jvmtiInterface_1;", start)
body = re.sub(r"/\*.*?\*/", "", header[start:end], flags=re.S)

functions = []
for declaration in body.split(";"):
    declaration = declaration.strip()
    if not declaration:
        continue
    match = re.search(
        r"(?P<return_type>[A-Za-z_][A-Za-z0-9_\s*]*?)\s*"
        r"\(\s*JNICALL\s*\*\s*(?P<name>[A-Za-z_][A-Za-z0-9_]*)\s*\)\s*"
        r"\((?P<params>.*)\)\s*$",
        declaration,
        re.S,
    )
    if not match:
        continue
    return_type = re.sub(r"\s+", " ", match.group("return_type")).strip()
    if return_type != "jvmtiError":
        raise RuntimeError(f"unsupported return type: {declaration}")
    params = re.sub(r"\s+", " ", match.group("params")).strip()
    functions.append((match.group("name"), params))

if len(functions) != 148:
    raise RuntimeError(f"expected 148 JVMTI functions, parsed {len(functions)}")


def split_params(params):
    result = []
    depth = 0
    current = []
    for char in params:
        if char in "([":
            depth += 1
        elif char in ")]":
            depth -= 1
        if char == "," and depth == 0:
            result.append("".join(current).strip())
            current = []
        else:
            current.append(char)
    if current:
        result.append("".join(current).strip())
    return result


def param_name(param):
    if param == "...":
        return None
    match = re.search(r"([A-Za-z_][A-Za-z0-9_]*)\s*(?:\[[^\]]*\])?\s*$", param)
    if not match:
        raise RuntimeError(f"cannot determine parameter name: {param}")
    return match.group(1)


lines = ["// Generated from jvmti.h by generate_jvmti_wrappers.py"]
for name, params in functions:
    if name in manual:
        continue
    names = [param_name(param) for param in split_params(params)]
    names = [value for value in names if value is not None]
    lines.append(f"static decltype(jvmtiInterface_1_::{name}) original_{name} = nullptr;")
    lines.append(f"static jvmtiError JNICALL wrap_{name}({params}) {{")
    lines.append("    if (g_log_all_jvmti) {")
    lines.append(f"        log_caller(\"{name}\", _ReturnAddress());")
    if "env" in names:
        lines.append(f"        logf(\"CALL {name} env=%p\", env);")
    else:
        lines.append(f"        logf(\"CALL {name}\");")
    lines.append("    }")
    lines.append(f"    jvmtiError result = original_{name}({', '.join(names)});")
    lines.append("    if (g_log_all_jvmti) {")
    if "env" in names:
        lines.append(f"        logf(\"RETURN {name} env=%p error=%d\", env, result);")
    else:
        lines.append(f"        logf(\"RETURN {name} error=%d\", result);")
    lines.append("    }")
    lines.append("    return result;")
    lines.append("}")
    lines.append("")

lines.append("static const JvmtiWrapInfo jvmti_wrap_infos[] = {")
for name, _ in functions:
    if name in manual:
        wrapper, original = manual[name]
    else:
        wrapper, original = f"wrap_{name}", f"original_{name}"
    lines.append(
        f"    {{ offsetof(jvmtiInterface_1_, {name}), \"{name}\", "
        f"reinterpret_cast<void*>({wrapper}), reinterpret_cast<void**>(&{original}) }},"
    )
lines.append("};")
lines.append("")

Path(sys.argv[2]).write_text("\n".join(lines), encoding="utf-8")
print(f"generated {len(functions)} JVMTI entries")
