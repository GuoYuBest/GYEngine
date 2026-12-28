package com.gyengine.rider;

import com.intellij.codeInsight.navigation.actions.GotoDeclarationHandler;
import com.intellij.openapi.editor.Editor;
import com.intellij.openapi.vfs.LocalFileSystem;
import com.intellij.psi.PsiComment;
import com.intellij.psi.PsiElement;
import com.intellij.psi.PsiLanguageInjectionHost;
import com.intellij.psi.PsiManager;
import com.intellij.psi.util.PsiTreeUtil;
import org.jetbrains.annotations.Nullable;

public final class GYEngineDeclarationHandler implements GotoDeclarationHandler {
    @Override
    public PsiElement @Nullable [] getGotoDeclarationTargets(@Nullable PsiElement sourceElement,
            int offset, Editor editor) {
        if (sourceElement == null ||
                PsiTreeUtil.getParentOfType(sourceElement, PsiComment.class, false) != null ||
                PsiTreeUtil.getParentOfType(sourceElement, PsiLanguageInjectionHost.class, false) != null) {
            return null;
        }
        var source = sourceElement.getContainingFile();
        var file = source.getVirtualFile();
        if (file == null || !file.isInLocalFileSystem()) {
            return null;
        }
        var range = sourceElement.getTextRange();
        String apiName = GYEngineScriptBindings.findApiName(source.getName(), source.getViewProvider().getContents(),
                range.getStartOffset(), range.getEndOffset());
        if (apiName == null) {
            return null;
        }
        var scriptPath = file.toNioPath();
        if (source.getName().equals("engine.d.ts") &&
                (scriptPath.getParent() == null || !scriptPath.getParent().getFileName().toString().equals("Scripts"))) {
            return null;
        }
        var engineSource = GYEngineScriptBindings.findEngineSource(scriptPath);
        if (engineSource == null) {
            return null;
        }
        var engineFile = LocalFileSystem.getInstance().findFileByNioFile(engineSource);
        if (engineFile == null) {
            return null;
        }
        var enginePsi = PsiManager.getInstance(source.getProject()).findFile(engineFile);
        if (enginePsi == null) {
            return null;
        }
        int callbackOffset = GYEngineScriptBindings.findCallbackOffset(enginePsi.getViewProvider().getContents(), apiName);
        var target = callbackOffset >= 0 ? enginePsi.findElementAt(callbackOffset) : null;
        return target == null ? null : new PsiElement[] { target };
    }
}
