"use client";

import { useEffect, useState } from "react";

export function useScrollDirection() {
    const [hidden, setHidden] = useState(false);

    useEffect(() => {
        let lastScrollY = window.scrollY;
        let ticking = false;

        const updateScrollDirection = () => {
            const currentScrollY = window.scrollY;
            const difference = currentScrollY - lastScrollY;

            // Always show at the top
            if (currentScrollY <= 0) {
                setHidden(false);
            }
            // Ignore tiny movements
            else if (Math.abs(difference) > 5) {
                setHidden(difference > 0);
            }

            lastScrollY = currentScrollY;
            ticking = false;
        };

        const handleScroll = () => {
            if (!ticking) {
                window.requestAnimationFrame(updateScrollDirection);
                ticking = true;
            }
        };

        const handleResize = () => {
            setHidden(false);
        };

        const mediaQuery = window.matchMedia("(max-width: 540px)");
        mediaQuery.addEventListener("change", handleResize, { passive: true });

        window.addEventListener("scroll", handleScroll, { passive: true });

        return () => {
            window.removeEventListener("scroll", handleScroll);
            mediaQuery.removeEventListener("change", handleResize);
        };
    }, []);

    return hidden;
}
