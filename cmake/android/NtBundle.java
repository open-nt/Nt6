// MIT License - see LICENSE
//
// Makes the Android App Bundle (.aab) of an application, the package Google Play takes, from what NtAndroidApk.cmake
// has built for its APK. Run at packaging time with the JDK that builds the application's Java:
//
//   java NtBundle.java <out.aab> <resources.zip> <dex dir> <lib dir>
//
// <resources.zip> is the output of `aapt2 link --proto-format`: the manifest and resource table in protocol buffer
// form, the compiled resources and the assets. <dex dir> holds classes*.dex (it may be missing, for an application
// without code) and <lib dir> one directory per ABI with its shared libraries. The bundle has one module, base:
//
//   base/manifest/AndroidManifest.xml   base/resources.pb   base/res/...   base/assets/...
//   base/dex/classes*.dex               base/lib/<abi>/*.so base/root/...  (any other file of <resources.zip>)
//   BundleConfig.pb
//
// BundleConfig.pb, written here without a protocol buffer library, says which version of the bundle format the
// bundle follows, that assets stay uncompressed in the APKs Play makes from it (QFile maps them, as from Nt's own
// APK), and that native libraries stay compressed, extracted at install as android:extractNativeLibs asks. The
// bundle is not signed here: jarsigner signs it with the upload key.

import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.util.Arrays;
import java.util.Enumeration;
import java.util.zip.ZipEntry;
import java.util.zip.ZipFile;
import java.util.zip.ZipOutputStream;

public final class NtBundle {
    // The bundle format the bundle follows, as bundletool's version: the one whose format is written here.
    private static final String FORMAT_VERSION = "1.17.1";

    private NtBundle() {}

    public static void main(String[] args) throws IOException {
        if (args.length != 4) {
            System.err.println("usage: java NtBundle.java <out.aab> <resources.zip> <dex dir> <lib dir>");
            System.exit(2);
        }
        final File out = new File(args[0]);
        final File temporary = new File(out.getPath() + ".tmp");
        try (ZipOutputStream zip = new ZipOutputStream(new FileOutputStream(temporary));
             ZipFile resources = new ZipFile(args[1])) {
            final Enumeration<? extends ZipEntry> entries = resources.entries();
            while (entries.hasMoreElements()) {
                final ZipEntry entry = entries.nextElement();
                if (entry.isDirectory())
                    continue;
                try (InputStream in = resources.getInputStream(entry)) {
                    put(zip, place(entry.getName()), in.readAllBytes());
                }
            }
            for (final File dex : sorted(new File(args[2]))) {
                if (dex.getName().startsWith("classes") && dex.getName().endsWith(".dex"))
                    put(zip, "base/dex/" + dex.getName(), Files.readAllBytes(dex.toPath()));
            }
            for (final File abi : sorted(new File(args[3]))) {
                if (!abi.isDirectory())
                    continue;
                for (final File library : sorted(abi)) {
                    if (library.isFile() && library.getName().endsWith(".so"))
                        put(zip, "base/lib/" + abi.getName() + "/" + library.getName(),
                            Files.readAllBytes(library.toPath()));
                }
            }
            put(zip, "BundleConfig.pb", bundleConfig());
        }
        Files.move(temporary.toPath(), out.toPath(), java.nio.file.StandardCopyOption.REPLACE_EXISTING);
    }

    // Where a file of the linked resources goes in the base module.
    private static String place(String name) {
        if (name.equals("AndroidManifest.xml"))
            return "base/manifest/AndroidManifest.xml";
        if (name.equals("resources.pb") || name.startsWith("res/") || name.startsWith("assets/"))
            return "base/" + name;
        return "base/root/" + name;
    }

    private static File[] sorted(File dir) {
        final File[] files = dir.listFiles();
        if (files == null)
            return new File[0];
        Arrays.sort(files);
        return files;
    }

    private static void put(ZipOutputStream zip, String name, byte[] data) throws IOException {
        final ZipEntry entry = new ZipEntry(name);
        entry.setTime(0L); // the same inputs make the same bundle
        zip.putNextEntry(entry);
        zip.write(data);
        zip.closeEntry();
    }

    // BundleConfig { bundletool { version }, optimizations { uncompress_native_libraries { enabled: false } },
    // compression { uncompressed_glob: "assets/**" } }, field numbers as in bundletool's config.proto.
    private static byte[] bundleConfig() {
        final byte[] bundletool = field(2, FORMAT_VERSION.getBytes(StandardCharsets.UTF_8));
        final byte[] optimizations = field(2, new byte[0]);
        final byte[] compression = field(1, "assets/**".getBytes(StandardCharsets.UTF_8));
        final ByteArrayOutputStream config = new ByteArrayOutputStream();
        config.writeBytes(field(1, bundletool));
        config.writeBytes(field(2, optimizations));
        config.writeBytes(field(3, compression));
        return config.toByteArray();
    }

    // A length-delimited field (wire type 2): its tag, its length and its bytes.
    private static byte[] field(int number, byte[] value) {
        final ByteArrayOutputStream out = new ByteArrayOutputStream();
        varint(out, (number << 3) | 2);
        varint(out, value.length);
        out.writeBytes(value);
        return out.toByteArray();
    }

    private static void varint(ByteArrayOutputStream out, int value) {
        while ((value & ~0x7f) != 0) {
            out.write((value & 0x7f) | 0x80);
            value >>>= 7;
        }
        out.write(value);
    }
}
