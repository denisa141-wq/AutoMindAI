package com.automindai.ecu;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Paint;
import android.view.View;

/** Read-only heatmap/wireframe preview for raw ECU table values. */
public final class EcuTableView extends View {
    private final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private int[][] values;
    private int minimum;
    private int span = 1;
    private boolean surfaceMode;

    public EcuTableView(Context context) { super(context); }

    public void show(int[][] source, boolean as3d) {
        if (source == null || source.length == 0 || source.length > 32
                || source[0] == null || source[0].length == 0 || source[0].length > 32) {
            throw new IllegalArgumentException("Table dimensions must be 1..32");
        }
        int columns = source[0].length;
        int[][] copy = new int[source.length][columns];
        int low = Integer.MAX_VALUE;
        int high = Integer.MIN_VALUE;
        for (int row = 0; row < source.length; row++) {
            if (source[row] == null || source[row].length != columns) {
                throw new IllegalArgumentException("Table must be rectangular");
            }
            copy[row] = source[row].clone();
            for (int value : copy[row]) { low = Math.min(low, value); high = Math.max(high, value); }
        }
        values = copy;
        minimum = low;
        span = Math.max(1, high - low);
        surfaceMode = as3d && source.length > 1 && columns > 1;
        invalidate();
    }

    public void setSurfaceMode(boolean enabled) {
        surfaceMode = enabled && values != null && values.length > 1 && values[0].length > 1;
        invalidate();
    }

    public boolean isSurfaceMode() { return surfaceMode; }

    @Override protected void onDraw(Canvas canvas) {
        super.onDraw(canvas);
        if (values == null || getWidth() <= 0 || getHeight() <= 0) return;
        if (surfaceMode) drawWireframe(canvas); else drawHeatmap(canvas);
    }

    private void drawHeatmap(Canvas canvas) {
        int rows = values.length, columns = values[0].length;
        float cellWidth = getWidth() / (float) columns;
        float cellHeight = getHeight() / (float) rows;
        paint.setTextAlign(Paint.Align.CENTER);
        paint.setTextSize(Math.max(8f, Math.min(14f, Math.min(cellWidth * 0.32f, cellHeight * 0.42f))));
        for (int row = 0; row < rows; row++) {
            for (int col = 0; col < columns; col++) {
                float level = level(row, col);
                paint.setColor(colour(level));
                float left = col * cellWidth, top = row * cellHeight;
                canvas.drawRect(left, top, left + cellWidth - 1f, top + cellHeight - 1f, paint);
                if (cellWidth >= 28f && cellHeight >= 18f) {
                    paint.setColor(level > 0.58f ? Color.BLACK : Color.WHITE);
                    canvas.drawText(String.valueOf(values[row][col]), left + cellWidth / 2f,
                            top + cellHeight * 0.68f, paint);
                }
            }
        }
    }

    private void drawWireframe(Canvas canvas) {
        int rows = values.length, columns = values[0].length;
        float stepX = getWidth() * 0.68f / Math.max(1, columns - 1);
        float skew = getWidth() * 0.25f / Math.max(1, rows - 1);
        float stepY = getHeight() * 0.48f / Math.max(1, rows - 1);
        paint.setStyle(Paint.Style.STROKE);
        paint.setStrokeWidth(2f);
        for (int row = 0; row < rows; row++) {
            for (int col = 0; col < columns; col++) {
                float x = getWidth() * 0.035f + col * stepX + row * skew;
                float y = getHeight() * 0.55f + row * stepY - level(row, col) * getHeight() * 0.42f;
                paint.setColor(colour(level(row, col)));
                if (col + 1 < columns) {
                    float nextY = getHeight() * 0.55f + row * stepY - level(row, col + 1) * getHeight() * 0.42f;
                    canvas.drawLine(x, y, x + stepX, nextY, paint);
                }
                if (row + 1 < rows) {
                    float nextY = getHeight() * 0.55f + (row + 1) * stepY - level(row + 1, col) * getHeight() * 0.42f;
                    canvas.drawLine(x, y, x + skew, nextY, paint);
                }
            }
        }
        paint.setStyle(Paint.Style.FILL);
    }

    private float level(int row, int col) { return (values[row][col] - minimum) / (float) span; }
    private static int colour(float value) {
        return Color.HSVToColor(new float[]{240f * (1f - Math.max(0f, Math.min(1f, value))), 0.78f, 0.92f});
    }
}
