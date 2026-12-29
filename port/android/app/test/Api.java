// List every Android and Java member that the app's sources use, for api.py to check against the app's minimum API.
// The arguments are the boot class path and then the source files.
// javac tells which overload and which field each source expression uses.
// Looking only at the class files would miss inlined constants.
import com.sun.source.tree.*;
import com.sun.source.util.*;
import java.util.*;
import java.util.regex.*;
import javax.lang.model.element.*;
import javax.lang.model.type.*;
import javax.tools.*;

public class Api extends TreePathScanner<Void, Integer> {
    private static final Pattern SDK_GUARD = Pattern.compile("\\(Build\\.VERSION\\.SDK_INT >= ([0-9]+)\\)");
    private final JavacTask task;
    private final Trees trees;

    Api(JavacTask task) {
        this.task = task;
        trees = Trees.instance(task);
    }

    private String name(TypeElement type) {
        return task.getElements().getBinaryName(type).toString().replace('.', '/');
    }

    // Return the JVM type descriptor used in the Android API list.
    // An L starts a class name and a [ starts an array. Primitive types use
    // their first letter except for boolean (Z) and long (J).
    private String descriptor(TypeMirror type) {
        return switch (type.getKind()) {
            case DECLARED -> "L" + name((TypeElement)((DeclaredType)type).asElement()) + ";";
            case ARRAY -> "[" + descriptor(((ArrayType)type).getComponentType());
            case TYPEVAR -> descriptor(task.getTypes().erasure(type));
            case BOOLEAN -> "Z";
            case LONG -> "J";
            default -> type.getKind().name().substring(0, 1);
        };
    }

    // Print the enclosing API guard, declaring class, member and source location
    // for api.py. Zero means there is no enclosing guard.
    // Leave out the app's own members and those of an array, such as length, whose owner javac calls Array.
    private void check(int minimum) {
        Element element = trees.getElement(getCurrentPath());
        if (element == null || !(element.getEnclosingElement() instanceof TypeElement owner))
            return;
        String type = name(owner);
        if (type.startsWith("io/github/kirklandsig/") || type.equals("Array"))
            return;
        String member = element.getSimpleName().toString();
        if (element instanceof ExecutableElement method) {
            StringBuilder args = new StringBuilder();
            for (VariableElement arg : method.getParameters())
                args.append(descriptor(arg.asType()));
            member += "(" + args + ")" + descriptor(method.getReturnType());
        } else if (!element.getKind().isField() || member.equals("class")
                || member.equals("this") || member.equals("super"))
            return;
        CompilationUnitTree file = getCurrentPath().getCompilationUnit();
        long pos = trees.getSourcePositions().getStartPosition(file, getCurrentPath().getLeaf());
        System.out.println(minimum + " " + type + " " + member + " " +
                file.getSourceFile().getName() + ":" + file.getLineMap().getLineNumber(pos));
    }

    // A test of the form Build.VERSION.SDK_INT >= N raises the minimum API level
    // only inside the true branch. Keep any stronger outer guard.
    public Void visitIf(IfTree tree, Integer minimum) {
        scan(tree.getCondition(), minimum);
        Matcher guard = SDK_GUARD.matcher(tree.getCondition().toString());
        int level = minimum;
        if (guard.matches())
            level = Math.max(level, Integer.parseInt(guard.group(1)));
        scan(tree.getThenStatement(), level);
        scan(tree.getElseStatement(), minimum);
        return null;
    }

    public Void visitIdentifier(IdentifierTree tree, Integer level) {
        check(level);
        return super.visitIdentifier(tree, level);
    }

    public Void visitMemberSelect(MemberSelectTree tree, Integer level) {
        check(level);
        return super.visitMemberSelect(tree, level);
    }

    public Void visitMemberReference(MemberReferenceTree tree, Integer level) {
        check(level);
        return super.visitMemberReference(tree, level);
    }

    public Void visitNewClass(NewClassTree tree, Integer level) {
        check(level);
        return super.visitNewClass(tree, level);
    }

    public static void main(String[] args) throws Exception {
        JavaCompiler compiler = ToolProvider.getSystemJavaCompiler();
        try (StandardJavaFileManager files = compiler.getStandardFileManager(null, null, null)) {
            var sources = files.getJavaFileObjectsFromStrings(Arrays.asList(args).subList(1, args.length));
            var options = List.of("-source", "8", "-target", "8", "-Xlint:-options", "-bootclasspath", args[0]);
            JavacTask task = (JavacTask)compiler.getTask(null, files, diagnostic -> {
                if (diagnostic.getKind() == Diagnostic.Kind.ERROR)
                    throw new IllegalArgumentException(diagnostic.toString());
            }, options, null, sources);
            var units = task.parse();
            task.analyze();
            new Api(task).scan(units, 0);
        }
    }
}
