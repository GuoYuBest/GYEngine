package com.gyengine.rider;

import java.io.IOException;
import java.nio.file.Files;
import java.nio.file.InvalidPathException;
import java.nio.file.Path;
import java.util.regex.Pattern;

final class GYEngineScriptBindings {
    private static final String API_OBJECT = "GYEngine";
    private static final Pattern API_NAME = Pattern.compile("[A-Za-z_][A-Za-z_0-9]*");
    private static final Pattern DECLARATION = Pattern.compile("\\bdeclare\\s+const\\s+GYEngine\\s*:\\s*\\{([^{}]*)}");
    private static final Pattern MEMBER = Pattern.compile("(?m)^[\\t ]*([A-Za-z_][A-Za-z_0-9]*)\\s*\\(");
    private static final Pattern PROJECT = Pattern.compile(
            "\\AGYPROJECT\\s+1\\s+\"(?:[^\\\"\\\\]|\\\\.)*\"\\s+\"((?:[^\\\"\\\\]|\\\\.)*)\"\\s*\\z");
    private static final Pattern QUOTED_ESCAPE = Pattern.compile("\\\\(.)");
    private static final Path BINDING_SOURCE = Path.of("Source", "GYEngine", "Engine", "Core", "ProjectScript.cpp");

    private GYEngineScriptBindings() {}

    static String findApiName(String fileName, CharSequence source, int startOffset, int endOffset) {
        if (!(fileName.endsWith(".ts") || fileName.endsWith(".tsx")) ||
                startOffset < 0 || startOffset >= endOffset || endOffset > source.length()) {
            return null;
        }
        var name = source.subSequence(startOffset, endOffset).toString();
        if (!API_NAME.matcher(name).matches()) {
            return null;
        }
        if (fileName.equals("engine.d.ts")) {
            var declarations = DECLARATION.matcher(source);
            while (declarations.find()) {
                if (startOffset >= declarations.start(1) && endOffset <= declarations.end(1)) {
                    var members = MEMBER.matcher(source).region(declarations.start(1), declarations.end(1));
                    while (members.find()) {
                        if (members.start(1) == startOffset && members.end(1) == endOffset) {
                            return name;
                        }
                    }
                }
            }
            return null;
        }

        int dot = skipSpaceBackward(source, startOffset) - 1;
        if (dot < 0 || source.charAt(dot) != '.') {
            return null;
        }
        int objectEnd = skipSpaceBackward(source, dot);
        int objectStart = objectEnd - API_OBJECT.length();
        if (objectStart < 0 || !API_OBJECT.contentEquals(source.subSequence(objectStart, objectEnd)) ||
                (objectStart > 0 && Character.isJavaIdentifierPart(source.charAt(objectStart - 1)))) {
            return null;
        }
        int qualifier = skipSpaceBackward(source, objectStart) - 1;
        return qualifier < 0 || source.charAt(qualifier) != '.' ? name : null;
    }

    private static int skipSpaceBackward(CharSequence source, int offset) {
        while (offset > 0 && Character.isWhitespace(source.charAt(offset - 1))) {
            --offset;
        }
        return offset;
    }

    static Path findProjectManifest(Path scriptFile) throws IOException {
        for (Path directory = scriptFile.getParent(); directory != null; directory = directory.getParent()) {
            try (var manifests = Files.newDirectoryStream(directory, "*.gyproject")) {
                Path onlyManifest = null;
                for (Path manifest : manifests) {
                    if (Files.isRegularFile(manifest)) {
                        if (onlyManifest != null) {
                            return null;
                        }
                        onlyManifest = manifest;
                    }
                }
                if (onlyManifest != null) {
                    return onlyManifest;
                }
            }
        }
        return null;
    }

    static Path findEngineSource(Path scriptFile) {
        try {
            Path manifest = findProjectManifest(scriptFile);
            if (manifest == null || Files.size(manifest) > 64 * 1024) {
                return null;
            }
            var descriptor = PROJECT.matcher(Files.readString(manifest));
            if (!descriptor.matches()) {
                return null;
            }
            var executable = Path.of(QUOTED_ESCAPE.matcher(descriptor.group(1)).replaceAll("$1"));
            if (!executable.isAbsolute()) {
                return null;
            }
            for (Path root = executable.normalize().getParent(); root != null; root = root.getParent()) {
                if (Files.isRegularFile(root.resolve("GYEngine.sln"))) {
                    Path binding = root.resolve(BINDING_SOURCE);
                    return Files.isRegularFile(binding) ? binding : null;
                }
            }
        } catch (IOException | InvalidPathException ignored) {
            // Disabled navigation is preferable to opening an unrelated project.
        }
        return null;
    }

    static int findCallbackOffset(CharSequence engineSource, String apiName) {
        var bindings = Pattern.compile("\\bBindFunction\\s*\\(\\s*\\w+\\s*,\\s*L\"" +
                Pattern.quote(apiName) + "\"\\s*,\\s*&([A-Za-z_][A-Za-z_0-9]*)\\s*\\)").matcher(engineSource);
        if (!bindings.find()) {
            return -1;
        }
        String callbackName = bindings.group(1);
        if (bindings.find()) {
            return -1;
        }
        var callbacks = Pattern.compile("\\bCALLBACK\\s+(" + Pattern.quote(callbackName) + ")\\s*\\(")
                .matcher(engineSource);
        if (!callbacks.find()) {
            return -1;
        }
        int offset = callbacks.start(1);
        return callbacks.find() ? -1 : offset;
    }
}
