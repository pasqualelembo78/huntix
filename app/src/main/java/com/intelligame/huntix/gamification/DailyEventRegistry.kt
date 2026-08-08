package com.intelligame.huntix.gamification

import java.util.Calendar

/**
 * DailyEventRegistry — maps days-of-week to daily events.
 *
 * Adding a new event is trivial:
 * 1. Create the Unity mode / native handler
 * 2. Add a DailyEvent(...) below with the correct dayOfWeek
 *
 * The system uses this registry to:
 * - Determine what event is happening today
 * - Schedule notifications
 * - Decide whether to show the daily event or a monthly event
 *
 * === v9: Rimossa Tombola Rapida (attività d'azzardo) ===
 * === Fase 6: rimossi i mini-giochi nativi (Briscola/Memory) →
 *     activityClass = null (il banner apre Unity Esplora) ===
 */
object DailyEventRegistry {

    private val events: List<DailyEvent> = listOf(
        DailyEvent(
            id = "briscola",
            title = "Briscola al Buio",
            description = "Sfida la CPU a briscola!",
            emoji = "\uD83C\uDCDC",
            colorHex = "#4CAF50",
            dayOfWeek = Calendar.TUESDAY,
            activityClass = null
        ),
        // ── Placeholder per i giorni rimanenti ──
        // Aggiungi qui nuovi eventi seguendo lo stesso pattern
    )

    fun getEventForDayOfWeek(dayOfWeek: Int): DailyEvent? {
        return events.firstOrNull { it.dayOfWeek == dayOfWeek }
    }

    fun getTodayEvent(): DailyEvent? {
        val today = Calendar.getInstance().get(Calendar.DAY_OF_WEEK)
        return getEventForDayOfWeek(today)
    }

    fun getAllEvents(): List<DailyEvent> = events.toList()

    fun hasEventForDay(dayOfWeek: Int): Boolean =
        getEventForDayOfWeek(dayOfWeek) != null
}
