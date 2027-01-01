package com.automindai

import android.content.Context
import android.graphics.Bitmap
import android.graphics.BitmapFactory
import android.graphics.Canvas
import android.graphics.Movie
import android.graphics.Paint
import android.graphics.Rect
import android.graphics.RectF
import android.os.SystemClock
import android.util.AttributeSet
import android.view.View
import kotlin.math.max
import com.automindai.avatar.AvatarPresentationPolicy
import com.automindai.avatar.AvatarPresentationState

/**
 * Local Android 2D avatar renderer.
 *
 * Classic style uses the supplied portrait and a four-frame mouth sprite while
 * speaking. Tech style plays a supplied 2D looping GIF animation. That GIF is
 * never treated as a 3D model; true 3D rendering is provided by MhrAvatar3DView.
 */
class AvatarPortraitView @JvmOverloads constructor(
    context: Context,
    attrs: AttributeSet? = null,
    defStyleAttr: Int = 0
) : View(context, attrs, defStyleAttr) {

    enum class Style { CLASSIC, TECH }

    private val paint = Paint(Paint.ANTI_ALIAS_FLAG or Paint.FILTER_BITMAP_FLAG)
    // Reuse draw rectangles; allocating these on every animation frame creates
    // avoidable GC pressure during 2D speech animation on lower-memory devices.
    private val speakingSource = Rect()
    private val portraitSource = Rect()
    private val bitmapDestination = RectF()
    private val portrait: Bitmap? =
        BitmapFactory.decodeResource(resources, R.drawable.assistant_portrait)
    private val speakingStrip: Bitmap? =
        BitmapFactory.decodeResource(resources, R.drawable.assistant_portrait_speaking)
    private val techMovie: Movie? = runCatching {
        resources.openRawResource(R.raw.assistant_portrait_tech).use { Movie.decodeStream(it) }
    }.getOrNull()

    private var animationStartedAt = SystemClock.uptimeMillis()
    private var reducedAnimationRate = false
    private var presentationState = AvatarPresentationState()

    var activity: String = AvatarPortraitMotion.IDLE
        set(value) {
            val normalized = AvatarPortraitMotion.normalizeActivity(value)
            if (field == normalized) return
            field = normalized
            animationStartedAt = SystemClock.uptimeMillis()
            invalidate()
        }

    var style: Style = Style.CLASSIC
        private set

    /** True only when the optional 2D tech-animation GIF was decoded successfully. */
    val hasTechAnimation: Boolean
        get() = techMovie?.let { it.width() > 0 && it.height() > 0 } == true

    fun setPresentationState(state: AvatarPresentationState) {
        presentationState = state.normalized()
        activity = presentationState.activity
        contentDescription = "2D-аватар AutoMindAI; состояние: ${presentationState.activity}; " +
            "эмоция: ${dominantEmotion(presentationState)}; viseme: ${presentationState.viseme}"
        invalidate()
    }

    private fun dominantEmotion(state: AvatarPresentationState): String {
        val values = listOf(
            "радость" to state.joy, "грусть" to state.sadness,
            "удивление" to state.surprise, "эмпатия" to state.empathy,
            "интерес" to state.interest, "усталость" to state.fatigue,
            "мотивация" to state.motivation, "любопытство" to state.curiosity
        )
        return values.maxByOrNull { it.second }?.takeIf { it.second >= 0.18f }?.first ?: "нейтральная"
    }

    fun setReducedAnimationRate(reduced: Boolean) {
        if (reducedAnimationRate == reduced) return
        reducedAnimationRate = reduced
        invalidate()
    }

    fun setPortraitStyle(next: Style) {
        if (style == next) return
        style = next
        animationStartedAt = SystemClock.uptimeMillis()
        contentDescription = when (next) {
            Style.CLASSIC -> "2D-фотография AutoMindAI"
            Style.TECH -> "2D GIF-анимация AutoMindAI; не является 3D-моделью"
        }
        invalidate()
    }

    override fun onDraw(canvas: Canvas) {
        super.onDraw(canvas)
        if (width <= 0 || height <= 0) return

        val elapsed = (SystemClock.uptimeMillis() - animationStartedAt).coerceAtLeast(0L)
        if (style == Style.TECH) {
            if (hasTechAnimation) {
                drawTechMovie(canvas, elapsed)
                if (isShown) postInvalidateDelayed(if (reducedAnimationRate) 67L else 33L)
            } else {
                canvas.drawColor(0xff172333.toInt())
                paint.color = 0xffffb86b.toInt()
                paint.textAlign = Paint.Align.CENTER
                paint.textSize = 14f * resources.displayMetrics.density
                canvas.drawText("2D GIF-анимация недоступна", width / 2f, height / 2f, paint)
                paint.color = android.graphics.Color.WHITE
            }
            return
        }

        val strip = speakingStrip
        if (activity == "speaking" && strip != null && strip.width >= 4) {
            val frameWidth = strip.width / FRAME_COUNT
            val frame = when (presentationState.viseme) {
                "mbp" -> 0
                "fv" -> 1
                "ee", "ih", "l", "th" -> 2
                "aa", "oh", "ou" -> 3
                else -> {
                    val mouthOpen = AvatarPresentationPolicy.speechMouthOpen(elapsed, speaking = true)
                    (mouthOpen * (FRAME_COUNT - 1) / 0.5f).toInt().coerceIn(0, FRAME_COUNT - 1)
                }
            }
            speakingSource.set(frame * frameWidth, 0, (frame + 1) * frameWidth, strip.height)
            drawBitmapCrop(canvas, strip, speakingSource)
            if (isShown) postInvalidateDelayed(AvatarPortraitMotion.frameIntervalMs(reducedAnimationRate))
            return
        }

        val still = portrait ?: speakingStrip
        if (still != null) {
            portraitSource.set(0, 0, still.width, still.height)
            drawBitmapCrop(canvas, still, portraitSource)
        } else {
            canvas.drawColor(0xff172333.toInt())
        }
    }

    private fun drawTechMovie(canvas: Canvas, elapsedMs: Long) {
        val movie = techMovie ?: return
        val movieWidth = movie.width().coerceAtLeast(1)
        val movieHeight = movie.height().coerceAtLeast(1)
        val duration = movie.duration().coerceAtLeast(1)
        movie.setTime((elapsedMs % duration).toInt())

        val scale = max(width.toFloat() / movieWidth, height.toFloat() / movieHeight)
        val drawnWidth = movieWidth * scale
        val drawnHeight = movieHeight * scale
        val left = (width - drawnWidth) / 2f
        val top = (height - drawnHeight) / 2f

        canvas.save()
        canvas.clipRect(0, 0, width, height)
        canvas.translate(left, top)
        canvas.scale(scale, scale)
        movie.draw(canvas, 0f, 0f, paint)
        canvas.restore()
    }

    private fun drawBitmapCrop(canvas: Canvas, bitmap: Bitmap, source: Rect) {
        val sourceWidth = source.width().coerceAtLeast(1)
        val sourceHeight = source.height().coerceAtLeast(1)
        val scale = max(width.toFloat() / sourceWidth, height.toFloat() / sourceHeight)
        val drawnWidth = sourceWidth * scale
        val drawnHeight = sourceHeight * scale
        bitmapDestination.set(
            (width - drawnWidth) / 2f,
            (height - drawnHeight) / 2f,
            (width + drawnWidth) / 2f,
            (height + drawnHeight) / 2f
        )
        canvas.save()
        canvas.clipRect(0, 0, width, height)
        canvas.drawBitmap(bitmap, source, bitmapDestination, paint)
        canvas.restore()
    }

    companion object {
        private const val FRAME_COUNT = 4
    }
}
