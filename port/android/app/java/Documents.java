// Read a folder selected in Android's picker for the copy worker.
// The provider supplies document IDs to open and names to use on disk.
package io.github.kirklandsig.halo2port;

import android.content.ContentResolver;
import android.database.Cursor;
import android.net.Uri;
import android.os.Bundle;
import android.provider.DocumentsContract;
import android.provider.DocumentsContract.Document;
import java.io.*;
import java.util.*;

final class Documents implements GameFiles.Tree {
    private final ContentResolver resolver;
    private final Uri tree;

    Documents(ContentResolver resolver, Uri tree) {
        this.resolver = resolver;
        this.tree = tree;
    }

    GameFiles scan() throws IOException {
        return new GameFiles(this, DocumentsContract.getTreeDocumentId(tree));
    }

    GameFiles scanPacks() throws IOException {
        return GameFiles.packs(this, DocumentsContract.getTreeDocumentId(tree));
    }

    public String name(String folder) throws IOException {
        Uri uri = DocumentsContract.buildDocumentUriUsingTree(tree, folder);
        try (Cursor cursor = resolver.query(uri, new String[] {Document.COLUMN_DISPLAY_NAME}, null, null, null)) {
            if (cursor == null || !cursor.moveToFirst() || cursor.getString(0) == null)
                throw new IOException();
            return cursor.getString(0);
        }
    }

    public List<GameFiles.Entry> children(String folder) throws IOException {
        Uri uri = DocumentsContract.buildChildDocumentsUriUsingTree(tree, folder);
        String[] columns = {Document.COLUMN_DISPLAY_NAME, Document.COLUMN_DOCUMENT_ID,
                Document.COLUMN_MIME_TYPE, Document.COLUMN_SIZE, Document.COLUMN_LAST_MODIFIED};
        List<GameFiles.Entry> entries = new ArrayList<>();
        try (Cursor cursor = resolver.query(uri, columns, null, null, null)) {
            if (cursor == null)
                throw new IOException();
            Bundle extras = cursor.getExtras();
            if (extras != null && (extras.getBoolean(DocumentsContract.EXTRA_LOADING)
                    || extras.getString(DocumentsContract.EXTRA_ERROR) != null))
                throw new IOException();
            while (cursor.moveToNext()) {
                boolean directory = Document.MIME_TYPE_DIR.equals(cursor.getString(2));
                // GameFiles rejects files of unknown size. A missing timestamp is allowed.
                entries.add(new GameFiles.Entry(cursor.getString(0), cursor.getString(1), directory,
                        cursor.isNull(3) ? -1 : cursor.getLong(3), cursor.isNull(4) ? 0 : cursor.getLong(4)));
            }
        }
        return entries;
    }

    public InputStream open(String file) throws IOException {
        InputStream stream = resolver.openInputStream(DocumentsContract.buildDocumentUriUsingTree(tree, file));
        if (stream == null)
            throw new IOException();
        return stream;
    }
}
