// SPDX-License-Identifier: GPL-2.0-or-later
package org.ps4recomps.androidui;

import android.app.Activity;
import android.graphics.Typeface;
import android.graphics.drawable.ColorDrawable;
import android.graphics.drawable.GradientDrawable;
import android.graphics.drawable.StateListDrawable;
import android.view.Gravity;
import android.view.KeyEvent;
import android.view.View;
import android.view.ViewGroup;
import android.widget.FrameLayout;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;

/**
 * Polished left-sliding native Android drawer overlay styled for ps4-recomps
 * (dark charcoal gradient, warm gold accent border and focus states, serif header,
 * touch + gamepad friendly rows, pinned version/credits footer).
 */
public final class NativeDrawerLayout {
    public static final int BG_TOP    = 0xff1b1d24;
    public static final int BG_BOTTOM = 0xff121318;
    public static final int ACCENT    = 0xffc6ad76;
    public static final int TEXT      = 0xffe8dfc9;
    public static final int MUTED     = 0xff8e9097;
    public static final int FOOTER    = 0xff6f7178;

    public interface Listener {
        void onDrawerOpened();
        void onDrawerClosed();
    }

    public static final class Row {
        public final LinearLayout root;
        private final TextView titleView;
        private final TextView detailView;

        Row(LinearLayout root, TextView titleView, TextView detailView) {
            this.root = root;
            this.titleView = titleView;
            this.detailView = detailView;
        }

        public void setTitle(String title) {
            if (titleView != null) titleView.setText(title);
        }

        public void setDetail(String detail) {
            if (detailView != null) {
                detailView.setText(detail != null ? detail : "");
                detailView.setVisibility(detail == null || detail.isEmpty() ? View.GONE : View.VISIBLE);
            }
        }
    }

    private final Activity activity;
    private final View scrim;
    private final LinearLayout drawer;
    private final LinearLayout items;
    private final int drawerWidthPx;
    private View firstItem;
    private Listener listener;
    private boolean open;

    public NativeDrawerLayout(Activity activity, ViewGroup hostContainer,
                              String titleText, String subtitleHint,
                              String footerHeader, String footerCredit) {
        this.activity = activity;
        this.drawerWidthPx = dp(320);

        scrim = new View(activity);
        scrim.setBackgroundColor(0x99000000);
        scrim.setVisibility(View.GONE);
        scrim.setOnClickListener(v -> close());
        hostContainer.addView(scrim, new FrameLayout.LayoutParams(
            ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));

        drawer = new LinearLayout(activity);
        drawer.setOrientation(LinearLayout.VERTICAL);
        GradientDrawable panelBg = new GradientDrawable(
            GradientDrawable.Orientation.TOP_BOTTOM, new int[]{BG_TOP, BG_BOTTOM});
        drawer.setBackground(panelBg);
        drawer.setElevation(dp(16));
        drawer.setVisibility(View.GONE);
        drawer.setClickable(true);

        items = new LinearLayout(activity);
        items.setOrientation(LinearLayout.VERTICAL);
        items.setPadding(dp(14), dp(20), dp(14), dp(16));

        ScrollView scroll = new ScrollView(activity);
        scroll.setFillViewport(false);
        scroll.addView(items);

        LinearLayout body = new LinearLayout(activity);
        body.setOrientation(LinearLayout.HORIZONTAL);
        body.addView(scroll, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.MATCH_PARENT, 1f));

        View goldEdge = new View(activity);
        goldEdge.setBackgroundColor(0x55c6ad76);
        body.addView(goldEdge, new LinearLayout.LayoutParams(dp(1), ViewGroup.LayoutParams.MATCH_PARENT));

        drawer.addView(body, new LinearLayout.LayoutParams(
            ViewGroup.LayoutParams.MATCH_PARENT, 0, 1f));

        TextView title = makeText(titleText, 24, TEXT);
        title.setTypeface(Typeface.SERIF, Typeface.BOLD);
        title.setLetterSpacing(0.02f);
        title.setPadding(dp(10), 0, 0, 0);
        title.setSingleLine(true);
        items.addView(title, new LinearLayout.LayoutParams(
            ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));

        if (subtitleHint != null && !subtitleHint.isEmpty()) {
            TextView hint = makeText(subtitleHint, 12, MUTED);
            hint.setPadding(dp(10), dp(2), 0, dp(6));
            items.addView(hint, new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));
        }

        if (footerHeader != null && !footerHeader.isEmpty()) {
            TextView about = makeText(footerHeader, 12, MUTED);
            about.setPadding(dp(24), dp(8), dp(14), 0);
            drawer.addView(about, new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));
        }
        if (footerCredit != null && !footerCredit.isEmpty()) {
            TextView credit = makeText(footerCredit, 10, FOOTER);
            credit.setPadding(dp(24), dp(2), dp(14), dp(14));
            drawer.addView(credit, new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));
        }

        FrameLayout.LayoutParams lp = new FrameLayout.LayoutParams(
            drawerWidthPx, ViewGroup.LayoutParams.MATCH_PARENT, Gravity.START);
        hostContainer.addView(drawer, lp);
    }

    public void setListener(Listener listener) {
        this.listener = listener;
    }

    public boolean isOpen() {
        return open;
    }

    public void addSection(String label) {
        TextView t = makeText(label.toUpperCase(java.util.Locale.ROOT), 11, ACCENT);
        t.setLetterSpacing(0.15f);
        t.setTypeface(Typeface.DEFAULT_BOLD);
        t.setPadding(dp(10), dp(16), 0, dp(6));
        items.addView(t, new LinearLayout.LayoutParams(
            ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));
    }

    public Row addItem(String badgeGlyph, String titleText, String detailText, Runnable action) {
        LinearLayout row = new LinearLayout(activity);
        row.setOrientation(LinearLayout.HORIZONTAL);
        row.setGravity(Gravity.CENTER_VERTICAL);
        row.setPadding(dp(10), dp(8), dp(10), dp(8));
        row.setMinimumHeight(dp(48));
        row.setFocusable(true);
        row.setClickable(true);
        row.setOnClickListener(v -> {
            if (action != null) action.run();
        });
        row.setOnKeyListener((v, code, e) -> {
            if (code == KeyEvent.KEYCODE_BUTTON_B || e.getScanCode() == 305) {
                if (e.getAction() == KeyEvent.ACTION_UP) close();
                return true;
            }
            if (code == KeyEvent.KEYCODE_BUTTON_A || e.getScanCode() == 304) {
                if (e.getAction() == KeyEvent.ACTION_UP) v.performClick();
                return true;
            }
            return false;
        });

        StateListDrawable states = new StateListDrawable();
        GradientDrawable lit = new GradientDrawable();
        lit.setColor(0x33c6ad76);
        lit.setCornerRadius(dp(10));
        lit.setStroke(dp(1), 0x99c6ad76);
        GradientDrawable pressed = new GradientDrawable();
        pressed.setColor(0x44c6ad76);
        pressed.setCornerRadius(dp(10));
        states.addState(new int[]{android.R.attr.state_pressed}, pressed);
        states.addState(new int[]{android.R.attr.state_focused}, lit);
        states.addState(new int[]{}, new ColorDrawable(0));
        row.setBackground(states);

        TextView badge = makeText(badgeGlyph != null ? badgeGlyph : "\u2022", 16, ACCENT);
        badge.setGravity(Gravity.CENTER);
        LinearLayout.LayoutParams bp = new LinearLayout.LayoutParams(dp(26), dp(26));
        bp.rightMargin = dp(12);
        row.addView(badge, bp);

        LinearLayout texts = new LinearLayout(activity);
        texts.setOrientation(LinearLayout.VERTICAL);
        TextView title = makeText(titleText, 15, TEXT);
        texts.addView(title);

        TextView detail = makeText(detailText != null ? detailText : "", 12, MUTED);
        if (detailText == null || detailText.isEmpty()) {
            detail.setVisibility(View.GONE);
        }
        texts.addView(detail);

        row.addView(texts, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f));

        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(
            ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        lp.bottomMargin = dp(2);
        items.addView(row, lp);

        if (firstItem == null) firstItem = row;
        return new Row(row, title, detail);
    }

    public void open() {
        if (open) return;
        open = true;
        if (listener != null) listener.onDrawerOpened();
        scrim.animate().cancel();
        drawer.animate().cancel();
        scrim.setAlpha(0f);
        scrim.setVisibility(View.VISIBLE);
        scrim.animate().alpha(1f).setDuration(180).start();
        drawer.setTranslationX(-drawerWidthPx);
        drawer.setVisibility(View.VISIBLE);
        drawer.animate().translationX(0f).setDuration(210).start();
        if (firstItem != null) firstItem.requestFocus();
    }

    public void close() {
        if (!open) return;
        open = false;
        scrim.animate().cancel();
        drawer.animate().cancel();
        scrim.animate().alpha(0f).setDuration(160)
            .withEndAction(() -> scrim.setVisibility(View.GONE)).start();
        drawer.animate().translationX(-drawerWidthPx).setDuration(180)
            .withEndAction(() -> drawer.setVisibility(View.GONE)).start();
        if (listener != null) listener.onDrawerClosed();
    }

    public void toggle() {
        if (open) close(); else open();
    }

    private TextView makeText(String value, int sp, int color) {
        TextView t = new TextView(activity);
        t.setText(value);
        t.setTextSize(sp);
        t.setTextColor(color);
        return t;
    }

    private int dp(float n) {
        return Math.round(n * activity.getResources().getDisplayMetrics().density);
    }
}
