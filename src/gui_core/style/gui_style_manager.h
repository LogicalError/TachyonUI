#pragma once

#include <gui_core/style/gui_style.h>
#include <gui_core/style/gui_style_ref.h>
#include <gui_core/style/gui_gradient_manager.h>

#include <stdint.h>
#include <deque>
#include <vector>
#include <unordered_map>

namespace tachyon
{
    /// @addtogroup styling
    /// @{



    /// A box style's variants, one per visual element state (Style::kStateCount).
    using VisualBoxStyleStates = VisualBoxStyle[Style::kStateCount];
    /// A text style's variants, one per visual element state (Style::kStateCount).
    using VisualTextStyleStates = VisualTextStyle[Style::kStateCount];

    /// Per-element text overrides for StyleManager::WithTextOverride.
    struct TextOverride
    {
        FontID      font = FontID::Invalid; ///< Invalid = keep the base font
        LanguageTag language;               ///< empty = keep the base language
    };

    /// Units of a style's metrics: CSS pixels (scaled to the UI) or final pixels.
    enum class StyleUnits : uint8_t { Css, Pixels };

    /// Bakes serializable `Style`s into deduplicated runtime layout/visual styles;
    /// a StyleRef holds indices into the (possibly shared) pools.
    /// Each VisualColorStyle owns exactly one GradientHandle; Register / Create /
    /// Update / Destroy handle Acquire / Release, so callers never manage them.
    class StyleManager
    {
    public:
        /// Gradients of registered color styles are allocated from `gm`, which must outlive it.
        /// Registers the fallback style (FallbackStyle) first.
        explicit StyleManager(GradientManager& gm) noexcept;

        /// The style registered first, again after every ClearAll: the one a box drawn without
        /// a style (GPU box style 0) gets. A plain blue-grey box, so a missing style shows.
        StyleRef FallbackStyle() const noexcept { return m_fallbackStyle; }
        ~StyleManager();

        /// Bakes `s` into the pools, reusing identical entries, and returns its indices.
        /// `s` is in CSS px and stored at the UI scale (SetUIScale); StyleUnits::Pixels
        /// registers a style that is already at it (see ToPixels).
        StyleRef Register(const Style &s, StyleUnits units = StyleUnits::Css) noexcept;

        /// A style's variants for where an element is among its parent's children.
        struct ChildStyleRefs { StyleRef first, last, only; };
        /// Registers `s` as a style of its own (never shared, so its variants are its alone)
        /// with the styles its elements take as a first, last or only child (ElementStorage
        /// swaps them in when the parent's children are done). A variant changes the box only:
        /// its size, min/max, display and visibility are taken from `s`, as in CSS.
        StyleRef RegisterWithChildStyles(const Style& s, const Style& first, const Style& last, const Style& only,
                                         StyleUnits units = StyleUnits::Css) noexcept;
        /// The child styles of a style registered with them, by its layout style; nullptr for others.
        const ChildStyleRefs* GetChildStyles(LayoutStyleIndex index) const noexcept;
        /// Whether any style has child styles (a quick test before looking one up).
        bool HasChildStyles() const noexcept { return !m_childStyles.empty(); }
        /// A CSS-pixel style at the UI scale, as Register would store it.
        Style     ToPixels(const Style &s) const noexcept;
        /// A CSS-pixel text style at the UI scale.
        TextStyle ToPixels(const TextStyle &t) const noexcept;

        /// UI scale applied to every style as it's registered (see Register). Changing
        /// it affects later registrations only; re-register (theme reload) after.
        void  SetUIScale(float scale) noexcept { m_uiScale = scale > 0.0f ? scale : 1.0f; }
        float GetUIScale() const noexcept { return m_uiScale; } ///< see SetUIScale
        /// A size given in code (CSS px) at the UI scale: whole pixels, and a
        /// non-zero size stays at least 1.
        int32_t Px(int32_t cssPx) const noexcept { return int32_t(Px(float(cssPx))); }
        float   Px(float cssPx) const noexcept; ///< see Px(int32_t)

        /// A variant of `base` whose text uses another font and/or language, for one
        /// element's text (e.g. a text box). Unset fields keep the base style's values;
        /// layout and box styles are shared. Cheap to call every frame; a theme reload
        /// (ClearAll) drops the variants, so derive from the current base each frame.
        StyleRef WithTextOverride(StyleRef base, const TextOverride& textOverride) noexcept;

        /// A variant of `base` whose flex container wraps as `wrap` says (a tab bar that puts its
        /// tabs on several rows, say); the box and text styles are shared. `base` itself when it
        /// already wraps that way. Cheap to call every frame; ClearAll drops the variants.
        StyleRef WithFlexWrap(StyleRef base, FlexWrap wrap) noexcept;

        /// A variant of `base` whose text is set as `from`'s is in `state`: its font, text layout
        /// (alignment, trim), icon size and gap, and vertical padding (with `padding`), so at
        /// `from`'s height the text sits as high; on one line and never cut short. The colors and
        /// text shadows stay `base`'s, and so does the rest of its layout and its box. For text
        /// shown again elsewhere, looking the same. Without `padding`, `base`'s vertical padding:
        /// for the text's line alone. ClearAll drops the variants.
        StyleRef WithTextOf(StyleRef base, StyleRef from, tachyon::ElementState state, bool padding = true) noexcept;

        /// @name Lookups
        /// Each returns nullptr for an out-of-range index. The per-state getters ignore
        /// non-visual state bits; Disabled overrides every other state.
        ///@{
        const LayoutStyle*           GetLayoutStyle(LayoutStyleIndex index) const noexcept;
        const VisualColorStyle*      GetVisualColorStyle(VisualColorStyleIndex index) const noexcept;
        /// All state variants of a box style.
        const VisualBoxStyleStates*  GetVisualBoxStyles(VisualBoxStyleIndex index) const noexcept;
        const VisualBoxStyle*        GetVisualBoxStyle(VisualBoxStyleIndex index, tachyon::ElementState state) const noexcept;
        /// The variant for `state` plus Selection (selected text / ranges).
        const VisualBoxStyle*        GetSelectionVisualBoxStyle(VisualBoxStyleIndex index, tachyon::ElementState state = tachyon::ElementState::None) const noexcept;
        /// The variant for `state` plus Selection (selected text / ranges).
        const VisualTextStyle*       GetSelectionVisualTextStyle(VisualTextStyleIndex index, tachyon::ElementState state = tachyon::ElementState::None) const noexcept;
        /// All state variants of a text style.
        const VisualTextStyleStates* GetVisualTextStyles(VisualTextStyleIndex index) const noexcept;
        const VisualTextStyle*       GetVisualTextStyle(VisualTextStyleIndex index, tachyon::ElementState state) const noexcept;
        /// The shadows of a box style by its flat GPU index (ComputeGPUStyleIndex); nullptr if none.
        const VisualShadowStyle*     GetVisualShadowStyle(uint32_t gpuStyleIndex) const noexcept;
        /// A border-only box style in pixels: `widths` and `radius` with a `color` border and no
        /// background, registered once (until ClearAll).
        VisualBoxStyleIndex RegisterOutline(BoxEdges widths, BoxCorners radius, color4b color) noexcept;
        /// As RegisterOutline, its border the color style `color` (a slot an app color is
        /// written into, say): one box style for each slot and shape, whatever color the slot
        /// shows, so a changing color doesn't add a box style each time.
        VisualBoxStyleIndex RegisterOutline(BoxEdges widths, BoxCorners radius, VisualColorStyleIndex color) noexcept;
        /// For Style::stateLayer Content (Register does it): each hovered and pressed slot gets the
        /// slot's text color over its background without hover and press, 8% and 14%.
        static void ApplyStateLayer(Style& style) noexcept;
        /// The CSS opacity of a flat GPU style index (style and state); below 0 when not set.
        float                        GetOpacity(uint32_t gpuStyleIndex) const noexcept;
        /// A box style's state by its flat GPU index; nullptr out of range.
        const VisualBoxStyle*        GetVisualBoxStyleAt(uint32_t gpuStyleIndex) const noexcept;
        /// Whether the box style's background, by its flat GPU index, hides what's under it:
        /// a color or gradient with every stop opaque (not a texture).
        bool                         IsBoxBackgroundOpaque(uint32_t gpuStyleIndex) const noexcept;
        /// Whether a box in the style, by its flat GPU index, draws nothing: its background and
        /// every bordered edge's color are transparent, and none is a theme variable's (which
        /// can change) or a texture. Its shadows are drawn apart and don't count.
        bool                         IsBoxBlank(uint32_t gpuStyleIndex) const noexcept;
        ///@}

        /// Number of registered (deduplicated) styles in each pool.
        ///@{
        inline size_t LayoutStyleCount() const noexcept { return m_layoutStyles.size(); }

        inline size_t VisualBoxStyleCount() const noexcept { return m_visualBoxStyles.size() / Style::kStateCount; }

        inline size_t VisualTextStyleCount() const noexcept { return m_visualTextStyles.size() / Style::kStateCount; }

        inline size_t VisualColorStyleCount() const noexcept { return m_visualColorStyles.size(); }
        ///@}


        /// Horizontal padding plus border widths of a layout style, in pixels; 0 for an invalid index.
        inline int32_t GetBorderBoxWidth(LayoutStyleIndex layoutStyleIndex) const noexcept
        {
            const tachyon::LayoutStyle* ls = GetLayoutStyle(layoutStyleIndex);
            return ls == nullptr ? 0 : ls->GetBorderBoxWidth();
        }

    public:
        /// Color styles modified since the last upload.
        bool AreVisualColorStylesModified() const noexcept { return visualColorStylesModified; }

        /// Called by the renderer after uploading the color styles.
        void ResetVisualColorStylesModified() noexcept { visualColorStylesModified = false; }


        /// Box styles modified since the last upload.
        bool AreVisualBoxStylesModified() const noexcept { return visualBoxStylesModified; }

        /// Called by the renderer after uploading the box styles.
        void ResetVisualBoxStylesModified() noexcept { visualBoxStylesModified = false; }


        /// The flat box style pool (kStateCount entries per style), for GPU upload.
        std::span<const tachyon::VisualBoxStyle> GetVisualBoxStylesSpan() noexcept { return m_visualBoxStyles; }

        /// The color style pool, for GPU upload.
        std::span<const tachyon::VisualColorStyle> GetVisualColorStylesSpan() noexcept { return m_visualColorStyles; }

        /// Takes ownership of `incomingHandle`: released on a dedup hit, otherwise stored with the slot.
        /// With a `variable` (ColorStyle::variable), it's shared only with that variable's.
        VisualColorStyleIndex RegisterVisualColorStyle(const VisualColorStyle& s,
                                                       GradientHandle incomingHandle,
                                                       uint16_t variable = 0) noexcept;

        /// Bakes `s` and registers it, reusing an identical entry; the usual way to register
        /// a color. The manager owns the atlas slot.
        VisualColorStyleIndex RegisterColorStyle(const ColorStyle& s,
                                                 ImageIndex textureIndex = ImageIndex::Invalid) noexcept;

        /// Writes `s` into every registered fill of the theme variable `variable`
        /// (ColorStyle::variable): what's drawn with it changes on the next frame, with no
        /// registering again. Colors only made from it, such as a hover tint over it, stay
        /// until the styles are registered again. False when nothing has that variable.
        bool SetVariableColor(uint16_t variable, const ColorStyle& s) noexcept;

        // ---- On-demand (runtime-mutable) color style management ----

        /// A color style of its own that can be changed later (UpdateColorStyle); never
        /// shared with other registrations. Valid until DestroyColorStyle or ClearAll.
        /// With `row`, a gradient type takes those pixels as its ramp (a GradientF's).
        VisualColorStyleIndex CreateColorStyle(const ColorStyle& s, std::span<const color4b> row = {}) noexcept;

        /// Replaces the CreateColorStyle style at `idx` in place. The GPU copy is
        /// re-uploaded only when the contents changed. With `row`, as CreateColorStyle.
        void UpdateColorStyle(VisualColorStyleIndex idx, const ColorStyle& s, std::span<const color4b> row = {}) noexcept;

        /// Frees a CreateColorStyle style and its atlas slot; `idx` may be reused later.
        void DestroyColorStyle(VisualColorStyleIndex idx) noexcept;

        /// Releases every atlas slot and clears every style, for a theme reload; every
        /// index and StyleRef handed out before is invalid, so holders re-register (see
        /// Generation). The gradient atlas' GPU images are kept.
        void ClearAll() noexcept;

        /// Bumped by ClearAll. Anything that caches style indices across frames
        /// compares against it and re-registers when it changed.
        uint32_t Generation() const noexcept { return m_generation; }

        /// The renderer resolves logical page indices to physical bindless slots through it.
        GradientManager& GetGradientManager() noexcept { return m_gradientManager; }

    private:
        float m_uiScale = 1.0f;
        StyleRef m_fallbackStyle {};
        void RegisterFallbackStyle() noexcept;
        /// Register; `distinct` gives the style a layout style of its own, which no other
        /// registration will share.
        StyleRef RegisterImpl(const Style& s, StyleUnits units, bool distinct) noexcept;
        std::unordered_map<uint32_t, ChildStyleRefs> m_childStyles;   ///< by layout style index
        /// Deduplication helpers used by Register / RegisterVisualColorStyle.
        VisualColorStyleIndex TryDedupVisualColorStyle(const VisualColorStyle& s,
                                                       uint64_t hash) const noexcept;
        /// The index of `layoutStyle`, registering it when no equal one is; `distinct` always
        /// registers a new one, never shared.
        LayoutStyleIndex RegisterLayoutStyle(const LayoutStyle& layoutStyle, bool distinct) noexcept;
        VisualTextStyleIndex RegisterVisualTextStyles(const VisualTextStyle (&states)[Style::kStateCount],
                                                      uint64_t hash) noexcept;
        /// 1-based index of the deduplicated shadow style, 0 when there are no shadows.
        uint16_t RegisterShadows(const BoxShadow (&layers)[kMaxBoxShadows], const BoxShadow& ring, const BoxShadow& ringUnder, BoxCorners radius,
                                 float opacity) noexcept;

        GradientManager&             m_gradientManager;
        uint32_t                     m_generation = 0;
        std::unordered_map<uint64_t, VisualTextStyleIndex> m_textOverrides; ///< (base text style, override) -> variant
        std::unordered_map<uint64_t, StyleRef> m_textOfVariants;            ///< (base, from, state) -> WithTextOf

        /// deque: element rects hold LayoutStyle pointers across mid-frame registrations.
        std::deque<LayoutStyle>       m_layoutStyles;
        std::vector<VisualBoxStyle>   m_visualBoxStyles;
        /// Parallel to m_visualBoxStyles: kBoxOpaqueBackground and kBoxBlank, read per element.
        std::vector<uint8_t>          m_boxFlags;
        static constexpr uint8_t      kBoxOpaqueBackground = 1, kBoxBlank = 2;
        std::vector<VisualTextStyle>  m_visualTextStyles;
        std::vector<VisualColorStyle> m_visualColorStyles;
        std::vector<VisualShadowStyle> m_visualShadowStyles; ///< few: searched linearly at registration
        /// An outline's border: `color`, or the color style `colorIndex` when it's valid.
        struct Outline { BoxEdges widths; BoxCorners radius; color4b color; VisualColorStyleIndex colorIndex; VisualBoxStyleIndex index; };
        std::vector<Outline>           m_outlines;           ///< RegisterOutline's; few, searched linearly

        /// Parallel to m_visualColorStyles; invalid for texture-only entries.
        std::vector<GradientHandle>   m_visualColorStyleHandles;

        bool visualColorStylesModified = false;
        bool visualBoxStylesModified = false;

        /// Style hash -> indices sharing that hash (collisions).
        std::unordered_map<uint64_t, std::vector<LayoutStyleIndex>>      m_layoutHashMap;
        std::unordered_map<uint64_t, std::vector<VisualBoxStyleIndex>>   m_visualBoxHashMap;
        std::unordered_map<uint64_t, std::vector<VisualTextStyleIndex>>  m_visualTextHashMap;
        std::unordered_map<uint64_t, std::vector<VisualColorStyleIndex>> m_visualColorHashMap;
        /// A theme variable's fills (ColorStyle::variable), kept apart from the rest: each slot
        /// with the fill it was registered as, which a registration matches even after
        /// SetVariableColor wrote another color into the slot. That fill's atlas texel is held
        /// (registeredHandles), so no other color can be given it and match by mistake.
        struct VariableFills
        {
            std::vector<VisualColorStyleIndex> indices;
            std::vector<VisualColorStyle>      registeredAs;
            std::vector<GradientHandle>        registeredHandles;
        };
        std::unordered_map<uint16_t, VariableFills> m_variableColors;
        /// The color SetVariableColor last gave each variable: a fill registered later starts at it.
        std::unordered_map<uint16_t, ColorStyle> m_variableValues;

        /// Free list for on-demand (runtime-mutable) color style slots.
        std::vector<VisualColorStyleIndex> m_freeColorStyleSlots;
    };
    /// @}

    /// Makes `index` a color style of `color`: a new one while it's Invalid, else the one it
    /// is, changed in place. For a color the app gives and may change any frame.
    inline void SetColorStyle(StyleManager& styleManager, VisualColorStyleIndex& index, color4f color)
    {
        const ColorStyle style = ColorStyle::Create(color);
        if (index == VisualColorStyleIndex::Invalid)
            index = styleManager.CreateColorStyle(style);
        else
            styleManager.UpdateColorStyle(index, style);
    }
}
