-- Noetic Feedback Shunt CBM interceptor for Nether Attunement consequences.
-- Registers a single interception point instead of wrapping 27 separate JSON EoCs.

local nether = cata.get_service("mom.nether_attunement")

local SHUNT_BY_SEVERITY = {
    minor = {
        can_intercept = "EOC_PSI_SHUNT_CAN_INTERCEPT_MINOR",
        absorb = "EOC_PSI_SHUNT_ABSORB_MINOR",
    },
    moderate = {
        can_intercept = "EOC_PSI_SHUNT_CAN_INTERCEPT_MODERATE",
        absorb = "EOC_PSI_SHUNT_ABSORB_MODERATE",
    },
    severe = {
        can_intercept = "EOC_PSI_SHUNT_CAN_INTERCEPT_SEVERE",
        absorb = "EOC_PSI_SHUNT_ABSORB_SEVERE",
    },
}

nether.register_interceptor("mom.feedback_shunt", 100, function(ctx, entry)
    local tier = entry.severity and SHUNT_BY_SEVERITY[entry.severity]
    if not tier then
        return false
    end
    if ctx:test_eoc(tier.can_intercept) then
        ctx:run_eoc(tier.absorb)
        return true
    end
    return false
end)
