// Remember the disc image that the player plays from, and open it.
// Android's picker gives one document. The app keeps the right to read it from
// start to start and copies nothing.
package io.github.kirklandsig.halo2port;

import android.content.ContentResolver;
import android.content.Intent;
import android.content.SharedPreferences;
import android.database.Cursor;
import android.net.Uri;
import android.os.ParcelFileDescriptor;
import android.provider.OpenableColumns;
import java.io.*;

final class ImageChoice {
    private static final String IMAGE = "image";
    private static final int READ = Intent.FLAG_GRANT_READ_URI_PERMISSION;

    private final ContentResolver resolver;
    private final SharedPreferences preferences;

    ImageChoice(ContentResolver resolver, SharedPreferences preferences) {
        this.resolver = resolver;
        this.preferences = preferences;
    }

    // The document that the player chose, or null if there is none.
    Uri document() {
        String image = preferences.getString(IMAGE, null);
        return image == null ? null : Uri.parse(image);
    }

    // The name the provider gives the document, or "The file" if the name is unavailable.
    String name(Uri document) {
        try (Cursor cursor = resolver.query(document, new String[] {OpenableColumns.DISPLAY_NAME}, null, null, null)) {
            if (cursor != null && cursor.moveToFirst() && cursor.getString(0) != null)
                return cursor.getString(0);
        } catch (RuntimeException unknown) {
            // Use the same fallback as for an empty result.
        }
        return "The file";
    }

    // Opens a document for reading. The caller closes it.
    static ParcelFileDescriptor open(ContentResolver resolver, Uri document) throws IOException {
        try {
            ParcelFileDescriptor file = resolver.openFileDescriptor(document, "r");
            if (file != null)
                return file;
        } catch (RuntimeException refused) {
            // The right to read it may be gone, or the provider may have stopped.
        }
        throw new FileNotFoundException();
    }

    // Opens the document as a disc image. The caller closes the image.
    // DiscImage.Unusable tells why the game cannot play from this document.
    DiscImage look(Uri document) throws IOException {
        ParcelFileDescriptor file = open(resolver, document);
        FileInputStream stream = new ParcelFileDescriptor.AutoCloseInputStream(file);
        return new DiscImage(stream, stream.getChannel(), file.getFd(), name(document));
    }

    // Keeps the right to read the document and plays from it from now on. SecurityException if its provider gives no
    // such right.
    void keep(Uri document) throws IOException {
        resolver.takePersistableUriPermission(document, READ);
        Uri previous = document();
        if (!preferences.edit().putString(IMAGE, document.toString()).commit())
            throw new IOException();
        if (previous != null && !previous.equals(document))
            release(previous);
    }

    // Plays from the copied files again. The image itself stays where it is.
    void forget() {
        Uri previous = document();
        preferences.edit().remove(IMAGE).apply();
        if (previous != null)
            release(previous);
    }

    // Give up the saved right to read an image or a folder.
    void release(Uri document) {
        try {
            resolver.releasePersistableUriPermission(document, READ);
        } catch (SecurityException gone) {
            // The app may already have released it, or the player or provider may have withdrawn it.
        }
    }
}
