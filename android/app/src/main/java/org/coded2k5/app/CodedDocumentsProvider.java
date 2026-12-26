package org.coded2k5.app;

import android.content.Context;
import android.content.pm.ApplicationInfo;
import android.database.Cursor;
import android.database.MatrixCursor;
import android.net.Uri;
import android.os.CancellationSignal;
import android.os.ParcelFileDescriptor;
import android.provider.DocumentsContract;
import android.provider.DocumentsContract.Document;
import android.provider.DocumentsContract.Root;
import android.provider.DocumentsProvider;
import android.webkit.MimeTypeMap;

import java.io.File;
import java.io.FileNotFoundException;
import java.io.IOException;
import java.util.Locale;

/**
 * Exposes both Coded Arms (ms0) and Coded Arms: Contagion (ms0_contagion) Memory Cards
 * in Android's system Files app so players can copy, back up, or inspect saves directly.
 * Extracted disc / ISO files stay strictly outside the exposed roots.
 */
public final class CodedDocumentsProvider extends DocumentsProvider {
    private static final String ROOT_CA1 = "ms0";
    private static final String ROOT_CA2 = "ms0_contagion";
    private static final String ROOT_CA1_DBG = "ms0_debug";
    private static final String ROOT_CA2_DBG = "ms0_contagion_debug";

    private static final String[] ROOT_COLUMNS = {
            Root.COLUMN_ROOT_ID, Root.COLUMN_DOCUMENT_ID, Root.COLUMN_TITLE, Root.COLUMN_SUMMARY,
            Root.COLUMN_ICON, Root.COLUMN_FLAGS, Root.COLUMN_MIME_TYPES, Root.COLUMN_AVAILABLE_BYTES};
    private static final String[] DOCUMENT_COLUMNS = {
            Document.COLUMN_DOCUMENT_ID, Document.COLUMN_DISPLAY_NAME, Document.COLUMN_MIME_TYPE,
            Document.COLUMN_SIZE, Document.COLUMN_LAST_MODIFIED, Document.COLUMN_FLAGS};

    @Override
    public boolean onCreate() {
        return true;
    }

    private Context ctx() {
        Context c = getContext();
        if (c == null) throw new IllegalStateException("Provider not attached");
        return c;
    }

    private String authority() {
        return ctx().getPackageName() + ".saves";
    }

    private File rootDir(String rootId) throws FileNotFoundException {
        if (!ROOT_CA1.equals(rootId) && !ROOT_CA2.equals(rootId)
                && !ROOT_CA1_DBG.equals(rootId) && !ROOT_CA2_DBG.equals(rootId)) {
            throw new FileNotFoundException("Unknown Memory Card root: " + rootId);
        }
        File dir = new File(ctx().getFilesDir(), rootId);
        //noinspection ResultOfMethodCallIgnored
        dir.mkdirs();
        return dir;
    }

    private static String rootIdOf(String docId) throws FileNotFoundException {
        if (docId == null || docId.isEmpty()) throw new FileNotFoundException("Empty document id");
        int slash = docId.indexOf('/');
        return slash < 0 ? docId : docId.substring(0, slash);
    }

    private File resolve(String docId) throws FileNotFoundException {
        String rootId = rootIdOf(docId);
        File base = rootDir(rootId);
        String rel = docId.length() > rootId.length() ? docId.substring(rootId.length() + 1) : "";
        File file = rel.isEmpty() ? base : new File(base, rel);
        idOf(rootId, base, file);
        return file;
    }

    private static String idOf(String rootId, File base, File file) throws FileNotFoundException {
        try {
            String top = base.getCanonicalPath();
            String path = file.getCanonicalPath();
            if (path.equals(top)) return rootId;
            if (path.startsWith(top + File.separator)) {
                return rootId + "/" + path.substring(top.length() + 1).replace(File.separatorChar, '/');
            }
        } catch (IOException ignored) {
            // Rejected below
        }
        throw new FileNotFoundException("Outside Memory Card: " + file.getName());
    }

    private File existing(String docId) throws FileNotFoundException {
        File file = resolve(docId);
        if (!file.exists()) throw new FileNotFoundException("Missing document: " + docId);
        return file;
    }

    private Uri childrenUri(String folderId) {
        return DocumentsContract.buildChildDocumentsUri(authority(), folderId);
    }

    private void notifyChanged(String rootId, File folder) throws FileNotFoundException {
        String id = idOf(rootId, rootDir(rootId), folder);
        ctx().getContentResolver().notifyChange(childrenUri(id), null);
    }

    @Override
    public Cursor queryRoots(String[] projection) {
        ApplicationInfo app = ctx().getApplicationInfo();
        boolean debugBuild = (app.flags & ApplicationInfo.FLAG_DEBUGGABLE) != 0;
        String suffix = debugBuild ? " (debug)" : "";
        String base = app.loadLabel(ctx().getPackageManager()).toString();
        int flags = Root.FLAG_LOCAL_ONLY | Root.FLAG_SUPPORTS_CREATE | Root.FLAG_SUPPORTS_IS_CHILD;
        MatrixCursor cursor = new MatrixCursor(projection != null ? projection : ROOT_COLUMNS);

        addRoot(cursor, ROOT_CA1, base + " · Coded Arms" + suffix, "Memory Card (ms0)", app.icon, flags);
        addRoot(cursor, ROOT_CA2, base + " · Contagion" + suffix, "Memory Card (ms0_contagion)", app.icon, flags);
        if (new File(ctx().getFilesDir(), ROOT_CA1_DBG).isDirectory()) {
            addRoot(cursor, ROOT_CA1_DBG, base + " · Coded Arms Debug" + suffix, "Debug Memory Card", app.icon, flags);
        }
        if (new File(ctx().getFilesDir(), ROOT_CA2_DBG).isDirectory()) {
            addRoot(cursor, ROOT_CA2_DBG, base + " · Contagion Debug" + suffix, "Debug Memory Card", app.icon, flags);
        }
        return cursor;
    }

    private void addRoot(MatrixCursor cursor, String rootId, String title, String summary, int icon, int flags) {
        File dir = new File(ctx().getFilesDir(), rootId);
        //noinspection ResultOfMethodCallIgnored
        dir.mkdirs();
        cursor.newRow()
                .add(Root.COLUMN_ROOT_ID, rootId)
                .add(Root.COLUMN_DOCUMENT_ID, rootId)
                .add(Root.COLUMN_TITLE, title)
                .add(Root.COLUMN_SUMMARY, summary)
                .add(Root.COLUMN_ICON, icon)
                .add(Root.COLUMN_FLAGS, flags)
                .add(Root.COLUMN_MIME_TYPES, "*/*")
                .add(Root.COLUMN_AVAILABLE_BYTES, dir.getUsableSpace());
    }

    @Override
    public Cursor queryDocument(String docId, String[] projection) throws FileNotFoundException {
        MatrixCursor cursor = new MatrixCursor(projection != null ? projection : DOCUMENT_COLUMNS);
        String rootId = rootIdOf(docId);
        addRow(cursor, rootId, existing(docId));
        return cursor;
    }

    @Override
    public Cursor queryChildDocuments(String folderId, String[] projection, String sortOrder)
            throws FileNotFoundException {
        MatrixCursor cursor = new MatrixCursor(projection != null ? projection : DOCUMENT_COLUMNS);
        String rootId = rootIdOf(folderId);
        File[] files = existing(folderId).listFiles();
        if (files != null) {
            for (File f : files) addRow(cursor, rootId, f);
        }
        cursor.setNotificationUri(ctx().getContentResolver(), childrenUri(folderId));
        return cursor;
    }

    private void addRow(MatrixCursor cursor, String rootId, File file) throws FileNotFoundException {
        String id = idOf(rootId, rootDir(rootId), file);
        boolean top = id.equals(rootId);
        int flags = file.isDirectory() ? Document.FLAG_DIR_SUPPORTS_CREATE : Document.FLAG_SUPPORTS_WRITE;
        if (!top) flags |= Document.FLAG_SUPPORTS_DELETE | Document.FLAG_SUPPORTS_RENAME;
        String displayName = file.getName();
        if (top) {
            if (ROOT_CA2.equals(rootId)) displayName = "Contagion Memory Card";
            else if (ROOT_CA1_DBG.equals(rootId)) displayName = "Coded Arms Memory Card (Debug)";
            else if (ROOT_CA2_DBG.equals(rootId)) displayName = "Contagion Memory Card (Debug)";
            else displayName = "Coded Arms Memory Card";
        }
        cursor.newRow()
                .add(Document.COLUMN_DOCUMENT_ID, id)
                .add(Document.COLUMN_DISPLAY_NAME, displayName)
                .add(Document.COLUMN_MIME_TYPE, mimeType(file))
                .add(Document.COLUMN_SIZE, file.isDirectory() ? null : file.length())
                .add(Document.COLUMN_LAST_MODIFIED, file.lastModified())
                .add(Document.COLUMN_FLAGS, flags);
    }

    private static String mimeType(File file) {
        if (file.isDirectory()) return Document.MIME_TYPE_DIR;
        String name = file.getName();
        int dot = name.lastIndexOf('.');
        String ext = dot >= 0 ? name.substring(dot + 1).toLowerCase(Locale.ROOT) : "";
        String type = MimeTypeMap.getSingleton().getMimeTypeFromExtension(ext);
        return type != null ? type : "application/octet-stream";
    }

    @Override
    public String getDocumentType(String docId) throws FileNotFoundException {
        return mimeType(existing(docId));
    }

    @Override
    public boolean isChildDocument(String parentId, String docId) {
        try {
            String pRoot = rootIdOf(parentId);
            String cRoot = rootIdOf(docId);
            if (!pRoot.equals(cRoot)) return false;
            File base = rootDir(pRoot);
            String parent = idOf(pRoot, base, resolve(parentId));
            return idOf(cRoot, base, resolve(docId)).startsWith(parent + "/");
        } catch (FileNotFoundException e) {
            return false;
        }
    }

    @Override
    public ParcelFileDescriptor openDocument(String docId, String mode, CancellationSignal signal)
            throws FileNotFoundException {
        return ParcelFileDescriptor.open(existing(docId), ParcelFileDescriptor.parseMode(mode));
    }

    @Override
    public String createDocument(String folderId, String mimeType, String name) throws FileNotFoundException {
        String rootId = rootIdOf(folderId);
        File folder = existing(folderId);
        File file = newChild(folder, name);
        try {
            boolean made = Document.MIME_TYPE_DIR.equals(mimeType) ? file.mkdir() : file.createNewFile();
            if (!made) throw new FileNotFoundException("Cannot create " + name);
        } catch (IOException e) {
            throw new FileNotFoundException("Cannot create " + name + ": " + e.getMessage());
        }
        notifyChanged(rootId, folder);
        return idOf(rootId, rootDir(rootId), file);
    }

    @Override
    public String renameDocument(String docId, String name) throws FileNotFoundException {
        String rootId = rootIdOf(docId);
        File file = notRoot(rootId, docId);
        if (file.getName().equals(name)) return docId;
        File renamed = newChild(file.getParentFile(), name);
        if (!file.renameTo(renamed)) throw new FileNotFoundException("Cannot rename " + docId);
        revokeDocumentPermission(docId);
        notifyChanged(rootId, renamed.getParentFile());
        return idOf(rootId, rootDir(rootId), renamed);
    }

    @Override
    public void deleteDocument(String docId) throws FileNotFoundException {
        String rootId = rootIdOf(docId);
        File file = notRoot(rootId, docId);
        deleteRecursive(file);
        if (file.exists()) throw new FileNotFoundException("Cannot delete " + docId);
        revokeDocumentPermission(docId);
        notifyChanged(rootId, file.getParentFile());
    }

    private File notRoot(String rootId, String docId) throws FileNotFoundException {
        File file = existing(docId);
        if (idOf(rootId, rootDir(rootId), file).equals(rootId)) {
            throw new FileNotFoundException("The Memory Card root cannot be modified");
        }
        return file;
    }

    private static File newChild(File folder, String name) throws FileNotFoundException {
        if (name == null || name.isEmpty() || ".".equals(name) || "..".equals(name)
                || name.indexOf('/') >= 0 || name.indexOf('\\') >= 0 || name.indexOf('\0') >= 0) {
            throw new FileNotFoundException("Invalid file name");
        }
        int dot = name.lastIndexOf('.');
        String stem = dot > 0 ? name.substring(0, dot) : name;
        String ext = dot > 0 ? name.substring(dot) : "";
        File file = new File(folder, name);
        for (int i = 1; file.exists(); i++) {
            file = new File(folder, stem + " (" + i + ")" + ext);
        }
        return file;
    }

    private static void deleteRecursive(File f) {
        if (f == null || !f.exists()) return;
        if (f.isDirectory()) {
            File[] children = f.listFiles();
            if (children != null) {
                for (File c : children) deleteRecursive(c);
            }
        }
        //noinspection ResultOfMethodCallIgnored
        f.delete();
    }
}
