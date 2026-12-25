"""Check first-party C++ declarations without compiling optional projects or generating HTML."""

from pathlib import Path
import re
import subprocess
import sys
import tempfile
import xml.etree.ElementTree as ET


## @brief Read the prose in a Doxygen XML element.
# @details Include nested references so links to members still count as parameter names.
# @param node Optional XML element.
# @return Trimmed text or an empty string for a missing element.
def text(node):
    return "".join(node.itertext()).strip() if node is not None else ""


## @brief Find undocumented function and template arguments.
# @details Match each declaration against non-empty descriptions of the same parameter kind.
# @param node Declaration from the Doxygen index.
# @param details Detailed description element for this declaration.
# @return Missing parameter commands and names.
def missing_parameters(node, details):
    for kind, path, tag in (("param", "param", "@param"),
                            ("templateparam", "templateparamlist/param", "@tparam")):
        documented = set()
        for item in details.findall(f".//parameterlist[@kind='{kind}']/parameteritem"):
            if text(item.find("parameterdescription")):
                documented.update(text(name) for name in item.findall(".//parametername"))
        for arg in node.findall(path):
            name = arg.findtext("declname")
            if not name and kind == "templateparam":
                # Doxygen stores "typename T" together for a type parameter.
                name = text(arg.find("type")).split()[-1]
            if not name and text(arg.find("type")) in ("void", "..."):
                continue
            if name not in documented:
                yield f"{tag} {name or '(unnamed argument)'}"


## @brief Identify missing or empty documentation sections.
# @details Match parameter names against Doxygen's signature and exclude parameter and
# return descriptions when testing for a separate explanation.
# @param node Declaration in the disposable XML tree, modified when checking details.
# @param tags Documentation commands found at the declaration.
# @return Iterator of missing commands with argument names where applicable.
def missing_tags(node, tags):
    if "brief" not in tags or not text(node.find("briefdescription")):
        yield "@brief"
    details = node.find("detaileddescription")
    yield from missing_parameters(node, details)

    if node.get("kind") == "function":
        result = text(node.find("type"))
        if result and result != "void" and not text(details.find(".//simplesect[@kind='return']")):
            yield "@return"

    for paragraph in details.findall(".//para"):
        for child in list(paragraph):
            if child.tag in ("parameterlist", "simplesect"):
                paragraph.remove(child)
    if "details" not in tags or not text(details):
        yield "@details"


## @brief Iterate declarations with documentation requirements.
# @details Read each compound XML file as the index refers to it.
# @param index Path to Doxygen's XML index.
# @return Declaration elements in index order.
def declarations(index):
    for entry in ET.parse(index).iter("compound"):
        compound = ET.parse(index.with_name(entry.get("refid") + ".xml")).find("compounddef")
        for node in (compound, *compound.iter("memberdef")):
            if node.get("kind") in ("class", "struct", "union", "enum", "typedef", "function"):
                yield node


## @brief Check declaration contracts against a temporary Doxygen index.
# @details Extract even undocumented globals. Check local types left outside Doxygen's index separately.
# @param doxygen Path to the Doxygen executable.
# @param files First-party source paths relative to the working directory.
# @param output Temporary directory for the generated XML.
# @param comments Commands indexed by file and declaration line.
# @param types Candidate type names, consumed as Doxygen accounts for each declaration.
# @return True if extraction or a documentation check failed.
def check_docs(doxygen, files, output, comments, types):
    config = Path(__file__).resolve().parents[1] / "Doxyfile"
    inputs = " ".join(f'"{path}"' for path in files)
    settings = config.read_text() + f"""
INPUT = {inputs}
OUTPUT_DIRECTORY = "{output}"
GENERATE_HTML = NO
GENERATE_XML = YES
XML_PROGRAMLISTING = NO
EXTRACT_ALL = YES
"""
    status = subprocess.run([doxygen, "-"], input=settings, text=True)
    errors = status.returncode != 0
    index = output / "xml" / "index.xml"
    if not index.exists():
        sys.exit("Doxygen did not produce a source index")
    for node in declarations(index):
        location = node.find("location")
        file = Path(location.get("declfile", location.get("file")))
        line = int(location.get("declline", location.get("line")))
        name = node.findtext("compoundname") or node.findtext("name")
        types.pop((file, line), None)
        tags = comments.get((file, line))
        if not tags and "bodyfile" in location.attrib:
            # A using declaration may refer to the documented alias in another file.
            tags = comments.get((Path(location.get("bodyfile")), int(location.get("bodystart"))))
        missing = list(missing_tags(node, tags or set()))
        if missing:
            print(f"{file}:{line}: error: {name} needs " + ", ".join(missing), file=sys.stderr)
            errors = True
    # Doxygen omits types declared inside function bodies.
    for (file, line), name in types.items():
        for tag in ("brief", "details"):
            if tag not in comments.get((file, line), set()):
                print(f"{file}:{line}: error: {name} needs @{tag}", file=sys.stderr)
                errors = True
    return errors


# Tokenise before checking declarations. Raw strings can contain entire shaders or C++ fixtures.
TOKEN = re.compile(r'''//[^\n]*|/\*.*?\*/|(?:u8|u|U|L)?R"([^\s()\\]{0,16})\(.*?\)\1"|
                      "(?:\\.|[^"\\])*"|'(?:\\.|[^'\\\n])*'|\d[\w']*|\w+|::|->|[^\s]''', re.S | re.X)
ITERATORS = {
    "begin", "end", "cbegin", "cend", "rbegin", "rend", "crbegin", "crend",
    "find", "find_if", "find_if_not", "lower_bound", "upper_bound", "next", "prev",
    "min_element", "max_element", "search", "remove", "remove_if", "unique",
}
TYPED = {"get", "make_unique", "make_shared", "make_optional", "static_cast",
         "dynamic_cast", "reinterpret_cast", "const_cast", "bit_cast", "any_cast"}


## @brief Recognise opening delimiters in an initialiser.
# @details Treat a less-than inside a non-template group as a comparison.
# @param token Current source token.
# @param stack Pending closing delimiters.
# @return Matching closing delimiter or None for an ordinary token.
def closing_delimiter(token, stack):
    if token == "<" and stack and stack[-1] != ">":
        return None
    return {"(": ")", "[": "]", "{": "}", "<": ">"}.get(token)


## @brief Collect the outer operations in one initialiser.
# @details Collapse nested arguments, template arguments and lambda bodies to delimiter pairs.
# @param tokens C++ source tokens without comments.
# @param start Index immediately after the initialiser's equals sign.
# @return Tokens up to the end of the initialiser, with nested groups collapsed.
def initialiser_shape(tokens, start):
    stack = []
    parts = []
    for i in range(start, len(tokens)):
        token = tokens[i]
        if not stack and token in (";", ")", "}"):
            break
        if stack and token == stack[-1]:
            stack.pop()
            if not stack:
                parts[-1] += token
        elif closing := closing_delimiter(token, stack):
            if not stack:
                parts.append(token)
            stack.append(closing)
        elif not stack:
            parts.append(token)
    return parts


## @brief Classify a direct initialiser for type deduction.
# @details Remember iterator results and reject compound expressions with uncertain types.
# @param rhs Outer tokens of the initialiser.
# @param name Name being declared.
# @param iterators Visible iterator names, updated for iterator results.
# @return Whether the expression makes its type clear.
def allows_initialiser(rhs, name, iterators):
    if not rhs:
        return False
    if rhs[0] == "[]":
        return rhs[-1] == "{}"
    if len(rhs) == 1 and rhs[0] in iterators:
        iterators.add(name)
        return True
    # A typed call inside a larger expression does not establish its result type.
    if any(op in rhs for op in "+-*/%?!:|&^=,<>"):
        return False
    if rhs[0] == "new":
        return True
    if len(rhs) >= 2 and rhs[-1] == "()" and rhs[-2] in ITERATORS:
        iterators.add(name)
        return True
    return explicitly_typed(rhs)


## @brief Recognise typed calls and braced construction.
# @details A call result followed by braces does not name an explicit type.
# @param rhs Outer tokens of a direct initialiser.
# @return Whether the expression explicitly identifies its type.
def explicitly_typed(rhs):
    if len(rhs) >= 3 and rhs[-2:] == ["<>", "()"] and rhs[-3] in TYPED:
        return True
    return len(rhs) >= 2 and rhs[-1] == "{}" and rhs[-2] != "()"


## @brief Classify one use of type deduction.
# @details Recognise direct typed initialisers and record iterator names for later copies in scope.
# @param tokens C++ source tokens without comments.
# @param index Position of the auto keyword.
# @param iterators Visible iterator names, updated when a new iterator is recognised.
# @return True if this use meets a permitted source pattern.
def allows_auto(tokens, index, iterators):
    i = index + 1
    while tokens[i] in ("const", "volatile", "&", "*"):
        i += 1
    if tokens[i] == "[":
        # Structured bindings require deduction. Remember both iterators of equal_range.
        if tokens[i + 2] == "," and tokens[i + 4:i + 6] == ["]", "="]:
            if initialiser_shape(tokens, i + 6)[-2:] == ["equal_range", "()"]:
                iterators.update((tokens[i + 1], tokens[i + 3]))
        return True

    name = tokens[i]
    if tokens[i + 1] != "=":
        return False
    rhs = initialiser_shape(tokens, i + 2)
    return allows_initialiser(rhs, name, iterators)


## @brief Index documentation while tokenising a C++ file.
# @details Append sentinel tokens for lookahead without adding artificial source lines.
# @param source Source text.
# @param path File key for documentation.
# @param comments Destination for documentation commands.
# @return Tokens and their original line numbers.
def source_tokens(source, path, comments):
    tokens, lines = [], []
    line, pos = 1, 0
    tags = set()
    for match in TOKEN.finditer(source):
        token = match[0]
        line += source.count("\n", pos, match.start())
        pos = match.start()
        if token.startswith(("//", "/*")):
            if token.startswith(("///", "//!", "/**", "/*!")):
                tags.update(re.findall(r"[@\\](brief|details)\b", token))
            continue
        if tags:
            comments[path, line] = tags
        if token in (";", "{", "}"):
            tags = set()
        tokens.append(token)
        lines.append(line)

    # Terminate lookahead even on incomplete input during an edit.
    tokens.extend([";"] * 3)
    return tokens, lines


## @brief Check type deduction and index source documentation.
# @details Keep comments and literals out of the declaration scan while retaining original line numbers.
# @param path Source file to read.
# @param comments Destination for documentation commands keyed by file and line.
# @param types Destination for names of type declarations, including local types.
# @return True if any ambiguous use of auto was found.
def check_source(path, comments, types):
    source = path.read_text()
    tokens, lines = source_tokens(source, path, comments)
    iterator_scopes = [set()]
    errors = False
    for index, line in enumerate(lines):
        token, name, following = tokens[index:index + 3]
        if (token == "using" and following == "=") or (
                token in ("class", "struct", "enum", "union") and following in ("{", ":")):
            types[path, line] = name
        if token == "{":
            iterator_scopes.append(iterator_scopes[-1].copy())
        elif token == "}" and len(iterator_scopes) > 1:
            iterator_scopes.pop()
        elif token == "auto" and not allows_auto(tokens, index, iterator_scopes[-1]):
            print(f"{path}:{line}: error: replace ambiguous auto with an explicit type", file=sys.stderr)
            errors = True
    return errors


## @brief Run both checks for the current CMake build.
# @details Report both kinds of violation in one pass and remove temporary XML on exit.
# @param doxygen Path to the Doxygen executable.
# @param manifest File containing one absolute source path per line.
# @return Zero on success or one if either check failed.
def main(doxygen, manifest):
    files = [Path(line).relative_to(Path.cwd()) for line in manifest.read_text().splitlines()]
    comments, types = {}, {}
    errors = False
    for path in files:
        errors |= check_source(path, comments, types)
    with tempfile.TemporaryDirectory(dir=manifest.parent) as output:
        errors |= check_docs(doxygen, files, Path(output), comments, types)
    return int(errors)


if __name__ == "__main__":
    sys.exit(main(sys.argv[1], Path(sys.argv[2])))
