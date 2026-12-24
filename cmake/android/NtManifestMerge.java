// MIT License - see LICENSE
//
// Merges the manifests of the Android libraries (AARs) an application bundles into the manifest Nt writes for it.
// Run at packaging time by NtAndroidApk.cmake, with the JDK that builds the application's Java:
//
//   java NtManifestMerge.java <out> <manifest> <package> [--remove <name>]... [<library manifest>]...
//
// From each library it takes the permissions and features the application lacks, its <queries> entries, and the
// components and meta-data of its <application>. A component the manifest already has (the same element and
// android:name) gains the children it lacks rather than appearing twice. ${applicationId} becomes <package>.
// Every element whose android:name is given with --remove is left out, wherever it is: an application drops a
// library's component or setting that way. Attributes of the tools namespace, which only Gradle's merger reads,
// are dropped.

import java.io.File;
import java.io.StringReader;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.util.ArrayList;
import java.util.HashSet;
import java.util.List;
import java.util.Set;
import javax.xml.parsers.DocumentBuilderFactory;
import javax.xml.transform.OutputKeys;
import javax.xml.transform.Transformer;
import javax.xml.transform.TransformerFactory;
import javax.xml.transform.dom.DOMSource;
import javax.xml.transform.stream.StreamResult;
import org.w3c.dom.Attr;
import org.w3c.dom.Document;
import org.w3c.dom.Element;
import org.w3c.dom.NamedNodeMap;
import org.w3c.dom.Node;
import org.w3c.dom.NodeList;
import org.xml.sax.InputSource;

public final class NtManifestMerge {
    private static final String ANDROID = "http://schemas.android.com/apk/res/android";
    private static final String TOOLS = "http://schemas.android.com/tools";

    private NtManifestMerge() {}

    public static void main(String[] args) throws Exception {
        if (args.length < 3) {
            System.err.println("usage: NtManifestMerge <out> <manifest> <package> [--remove <name>]... [<library>]...");
            System.exit(2);
        }
        final String packageName = args[2];
        final Set<String> remove = new HashSet<>();
        final List<String> libraries = new ArrayList<>();
        for (int i = 3; i < args.length; ++i) {
            if (args[i].equals("--remove") && i + 1 < args.length)
                remove.add(args[++i]);
            else
                libraries.add(args[i]);
        }
        final Document base = parse(new File(args[1]), packageName);
        final Element manifest = base.getDocumentElement();
        final Element application = child(manifest, "application");
        for (String path : libraries) {
            final Element library = parse(new File(path), packageName).getDocumentElement();
            for (Element e : children(library)) {
                switch (e.getTagName()) {
                case "uses-permission":
                case "uses-permission-sdk-23":
                case "uses-feature":
                    if (named(manifest, e.getTagName(), name(e)) == null)
                        manifest.insertBefore(base.importNode(e, true), firstOf(manifest, "queries", "application"));
                    break;
                case "queries": {
                    Element queries = child(manifest, "queries");
                    if (queries == null) {
                        queries = base.createElement("queries");
                        manifest.insertBefore(queries, application);
                    }
                    for (Element q : children(e))
                        queries.appendChild(base.importNode(q, true));
                    break;
                }
                case "application":
                    if (application != null)
                        for (Element c : children(e))
                            merge(base, application, c);
                    break;
                default:
                    break; // <uses-sdk> and the rest are the application's to set
                }
            }
        }
        removeNamed(manifest, remove);
        stripTools(manifest);
        stripBlankText(manifest);

        final Transformer out = TransformerFactory.newInstance().newTransformer();
        out.setOutputProperty(OutputKeys.INDENT, "yes");
        out.setOutputProperty(OutputKeys.ENCODING, "utf-8");
        out.transform(new DOMSource(base), new StreamResult(new File(args[0])));
    }

    // A library's component or setting goes in once: one the application has already gains what it lacks.
    private static void merge(Document base, Element into, Element element) {
        final String name = name(element);
        final Element existing = name.isEmpty() ? null : named(into, element.getTagName(), name);
        if (existing == null) {
            into.appendChild(base.importNode(element, true));
            return;
        }
        for (Element c : children(element)) {
            final String childName = name(c);
            if (childName.isEmpty() || named(existing, c.getTagName(), childName) == null)
                existing.appendChild(base.importNode(c, true));
        }
    }

    private static Document parse(File file, String packageName) throws Exception {
        final String text = new String(Files.readAllBytes(file.toPath()), StandardCharsets.UTF_8)
                                .replace("${applicationId}", packageName);
        final DocumentBuilderFactory factory = DocumentBuilderFactory.newInstance();
        factory.setNamespaceAware(true);
        factory.setExpandEntityReferences(false);
        factory.setFeature("http://apache.org/xml/features/disallow-doctype-decl", true);
        return factory.newDocumentBuilder().parse(new InputSource(new StringReader(text)));
    }

    private static String name(Element e) { return e.getAttributeNS(ANDROID, "name"); }

    private static List<Element> children(Element parent) {
        final List<Element> out = new ArrayList<>();
        final NodeList nodes = parent.getChildNodes();
        for (int i = 0; i < nodes.getLength(); ++i)
            if (nodes.item(i) instanceof Element)
                out.add((Element)nodes.item(i));
        return out;
    }

    private static Element child(Element parent, String tag) {
        for (Element e : children(parent))
            if (e.getTagName().equals(tag))
                return e;
        return null;
    }

    private static Element firstOf(Element parent, String... tags) {
        for (Element e : children(parent))
            for (String tag : tags)
                if (e.getTagName().equals(tag))
                    return e;
        return null;
    }

    private static Element named(Element parent, String tag, String name) {
        for (Element e : children(parent))
            if (e.getTagName().equals(tag) && name(e).equals(name))
                return e;
        return null;
    }

    private static void removeNamed(Element parent, Set<String> names) {
        for (Element e : children(parent)) {
            if (names.contains(name(e)))
                parent.removeChild(e);
            else
                removeNamed(e, names);
        }
    }

    // The layout of the inputs: written out again, the result is indented once, not once per input.
    private static void stripBlankText(Node node) {
        for (Node c = node.getFirstChild(); c != null;) {
            final Node next = c.getNextSibling();
            if (c.getNodeType() == Node.TEXT_NODE && c.getTextContent().trim().isEmpty())
                node.removeChild(c);
            else
                stripBlankText(c);
            c = next;
        }
    }

    private static void stripTools(Element element) {
        final NamedNodeMap attributes = element.getAttributes();
        for (int i = attributes.getLength() - 1; i >= 0; --i) {
            final Attr a = (Attr)attributes.item(i);
            if (TOOLS.equals(a.getNamespaceURI()) || TOOLS.equals(a.getValue()) && "xmlns".equals(a.getPrefix()))
                element.removeAttributeNode(a);
        }
        for (Element c : children(element))
            stripTools(c);
    }
}
