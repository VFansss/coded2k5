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
 * Shows coded2k5's Memory Cards (Coded Arms and Contagion) in Android's system file picker
 * and third-party SAF managers (MiXplorer, Material Files, AOSP Files).
 * Mirrors hell2k's SaveDocumentsProvider root schema so DocumentsUI always discovers it.
 * Extracted disc / ISO files stay strictly private and unreachable.
 */
public final class CodedDocumentsProvider extends DocumentsProvider {
    static final String ROOT_ID = "coded2k5";
    private static final String SUB_CA1 = "ms0";
    private static final String SUB_CA2 = "ms0_contagion";
    private static final String SUB_CA1_DBG = "ms0_debug";
    private static final String SUB_CA2_DBG = "ms0_contagion_debug";

    // Exact 6-column schema used by hell2k's SaveDocumentsProvider (no COLUMN_MIME_TYPES filter).
    private static final String[] ROOT_COLUMNS = {
            Root.COLUMN_ROOT_ID, Root.COLUMN_DOCUMENT_ID, Root.COLUMN_TITLE, Root.COLUMN_SUMMARY,
            Root.COLUMN_ICON, Root.COLUMN_FLAGS};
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

    private static boolean isAllowedSub(String sub) {
        return SUB_CA1.equals(sub) || SUB_CA2.equals(sub)
                || SUB_CA1_DBG.equals(sub) || SUB_CA2_DBG.equals(sub);
    }

    private File subDir(String sub) throws FileNotFoundException {
        if (!isAllowedSub(sub)) throw new FileNotFoundException("Unknown Memory Card: " + sub);
        File dir = new File(ctx().getFilesDir(), sub);
        //noinspection ResultOfMethodCallIgnored
        dir.mkdirs();
        return dir;
    }

    private static String subOf(String docId) throws FileNotFoundException {
        if (docId == null || !docId.startsWith(ROOT_ID + "/")) {
            throw new FileNotFoundException("Invalid document id: " + docId);
        }
        String rest = docId.substring(ROOT_ID.length() + 1);
        int slash = rest.indexOf('/');
        String sub = slash < 0 ? rest : rest.substring(0, slash);
        if (!isAllowedSub(sub)) throw new FileNotFoundException("Outside Memory Card: " + docId);
        return sub;
    }

    private File resolve(String docId) throws FileNotFoundException {
        String sub = subOf(docId);
        File base = subDir(sub);
        String prefix = ROOT_ID + "/" + sub;
        String rel = docId.length() > prefix.length() ? docId.substring(prefix.length() + 1) : "";
        File file = rel.isEmpty() ? base : new File(base, rel);
        idOf(sub, base, file);
        return file;
    }

    private static String idOf(String sub, File base, File file) throws FileNotFoundException {
        try {
            String top = base.getCanonicalPath();
            String path = file.getCanonicalPath();
            if (path.equals(top)) return ROOT_ID + "/" + sub;
            if (path.startsWith(top + File.separator)) {
                return ROOT_ID + "/" + sub + "/" + path.substring(top.length() + 1).replace(File.separatorChar, '/');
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

    private void notifyChanged(String sub, File folder) throws FileNotFoundException {
        String id = idOf(sub, subDir(sub), folder);
        ctx().getContentResolver().notifyChange(childrenUri(id), null);
    }

    @Override
    public Cursor queryRoots(String[] projection) {
        ApplicationInfo app = ctx().getApplicationInfo();
        boolean debug = (app.flags & ApplicationInfo.FLAG_DEBUGGABLE) != 0;
        MatrixCursor cursor = new MatrixCursor(projection != null ? projection : ROOT_COLUMNS);
        cursor.newRow()
                .add(Root.COLUMN_ROOT_ID, ROOT_ID)
                .add(Root.COLUMN_DOCUMENT_ID, ROOT_ID)
                .add(Root.COLUMN_TITLE, app.loadLabel(ctx().getPackageManager()) + (debug ? " (debug)" : ""))
                .add(Root.COLUMN_SUMMARY, "Memory Card")
                .add(Root.COLUMN_ICON, R.mipmap.ic_launcher)
                .add(Root.COLUMN_FLAGS, Root.FLAG_LOCAL_ONLY | Root.FLAG_SUPPORTS_CREATE | Root.FLAG_SUPPORTS_IS_CHILD);
        return cursor;
    }

    @Override
    public Cursor queryDocument(String docId, String[] projection) throws FileNotFoundException {
        MatrixCursor cursor = new MatrixCursor(projection != null ? projection : DOCUMENT_COLUMNS);
        if (ROOT_ID.equals(docId)) {
            cursor.newRow()
                    .add(Document.COLUMN_DOCUMENT_ID, ROOT_ID)
                    .add(Document.COLUMN_DISPLAY_NAME, "Memory Card")
                    .add(Document.COLUMN_MIME_TYPE, Document.MIME_TYPE_DIR)
                    .add(Document.COLUMN_SIZE, null)
                    .add(Document.COLUMN_LAST_MODIFIED, System.currentTimeMillis())
                    .add(Document.COLUMN_FLAGS, 0);
            return cursor;
        }
        String sub = subOf(docId);
        addRow(cursor, sub, existing(docId));
        return cursor;
    }

    @Override
    public Cursor queryChildDocuments(String folderId, String[] projection, String sortOrder)
            throws FileNotFoundException {
        MatrixCursor cursor = new MatrixCursor(projection != null ? projection : DOCUMENT_COLUMNS);
        if (ROOT_ID.equals(folderId)) {
            addRow(cursor, SUB_CA1, subDir(SUB_CA1));
            addRow(cursor, SUB_CA2, subDir(SUB_CA2));
            if (new File(ctx().getFilesDir(), SUB_CA1_DBG).isDirectory()) {
                addRow(cursor, SUB_CA1_DBG, subDir(SUB_CA1_DBG));
            }
            if (new File(ctx().getFilesDir(), SUB_CA2_DBG).isDirectory()) {
                addRow(cursor, SUB_CA2_DBG, subDir(SUB_CA2_DBG));
            }
            cursor.setNotificationUri(ctx().getContentResolver(), childrenUri(ROOT_ID));
            return cursor;
        }
        String sub = subOf(folderId);
        File[] files = existing(folderId).listFiles();
        if (files != null) {
            for (File f : files) addRow(cursor, sub, f);
        }
        cursor.setNotificationUri(ctx().getContentResolver(), childrenUri(folderId));
        return cursor;
    }

    private void addRow(MatrixCursor cursor, String sub, File file) throws FileNotFoundException {
        String id = idOf(sub, subDir(sub), file);
        boolean isCardRoot = id.equals(ROOT_ID + "/" + sub);
        int flags = file.isDirectory() ? Document.FLAG_DIR_SUPPORTS_CREATE : Document.FLAG_SUPPORTS_WRITE;
        if (!isCardRoot) flags |= Document.FLAG_SUPPORTS_DELETE | Document.FLAG_SUPPORTS_RENAME;
        String displayName = file.getName();
        if (isCardRoot) {
            if (SUB_CA2.equals(sub)) displayName = "Contagion (ms0_contagion)";
            else if (SUB_CA1_DBG.equals(sub)) displayName = "Coded Arms Debug (ms0_debug)";
            else if (SUB_CA2_DBG.equals(sub)) displayName = "Contagion Debug (ms0_contagion_debug)";
            else displayName = "Coded Arms (ms0)";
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
        if (ROOT_ID.equals(docId)) return Document.MIME_TYPE_DIR;
        return mimeType(existing(docId));
    }

    @Override
    public boolean isChildDocument(String parentId, String docId) {
        if (parentId == null || docId == null) return false;
        if (parentId.equals(docId)) return true;
        if (ROOT_ID.equals(parentId)) {
            try {
                resolve(docId);
                return true;
            } catch (FileNotFoundException e) {
                return false;
            }
        }
        try {
            String pSub = subOf(parentId);
            String cSub = subOf(docId);
            if (!pSub.equals(cSub)) return false;
            File base = subDir(pSub);
            String parent = idOf(pSub, base, resolve(parentId));
            String child = idOf(cSub, base, resolve(docId));
            return child.equals(parent) || child.startsWith(parent + "/");
        } catch (FileNotFoundException e) {
            return false;
        }
    }

    @Override
    public ParcelFileDescriptor openDocument(String docId, String mode, CancellationSignal signal)
            throws FileNotFoundException {
        if (ROOT_ID.equals(docId)) throw new FileNotFoundException("Cannot open root directory");
        return ParcelFileDescriptor.open(existing(docId), ParcelFileDescriptor.parseMode(mode));
    }

    @Override
    public String createDocument(String folderId, String mimeType, String name) throws FileNotFoundException {
        if (ROOT_ID.equals(folderId)) throw new FileNotFoundException("Create files inside Coded Arms or Contagion");
        String sub = subOf(folderId);
        File folder = existing(folderId);
        File file = newChild(folder, name);
        try {
            boolean made = Document.MIME_TYPE_DIR.equals(mimeType) ? file.mkdir() : file.createNewFile();
            if (!made) throw new FileNotFoundException("Cannot create " + name);
        } catch (IOException e) {
            throw new FileNotFoundException("Cannot create " + name + ": " + e.getMessage());
        }
        notifyChanged(sub, folder);
        return idOf(sub, subDir(sub), file);
    }

    @Override
    public String renameDocument(String docId, String name) throws FileNotFoundException {
        String sub = subOf(docId);
        File file = notCardRoot(sub, docId);
        if (file.getName().equals(name)) return docId;
        File renamed = newChild(file.getParentFile(), name);
        if (!file.renameTo(renamed)) throw new FileNotFoundException("Cannot rename " + docId);
        revokeDocumentPermission(docId);
        notifyChanged(sub, renamed.getParentFile());
        return idOf(sub, subDir(sub), renamed);
    }

    @Override
    public void deleteDocument(String docId) throws FileNotFoundException {
        String sub = subOf(docId);
        File file = notCardRoot(sub, docId);
        deleteRecursive(file);
        if (file.exists()) throw new FileNotFoundException("Cannot delete " + docId);
        revokeDocumentPermission(docId);
        notifyChanged(sub, file.getParentFile());
    }

    private File notCardRoot(String sub, String docId) throws FileNotFoundException {
        File file = existing(docId);
        if (idOf(sub, subDir(sub), file).equals(ROOT_ID + "/" + sub)) {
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
