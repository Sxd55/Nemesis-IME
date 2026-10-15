// Original code extracted verbatim from original-generative-reference.html.
let lastPage = -1;
let originalGenerativeActive = false;
  function applyStyleClass(stIdx) {
    const st = stylesInfo.find(s => s.id === stIdx) || stylesInfo[0];
    stIdx = st.id;
    candBox.className = "cand-box " + st.cls + (st.hl ? " use-hl" : "");

    document.querySelectorAll(".menu-style-btn").forEach(b => b.classList.remove("selected"));
    const b = document.getElementById("style-btn-" + stIdx);
    if (b) b.classList.add("selected");
  }

  function updateOriginalGenerativeState(state) {
    window.__lastState = state;

    document.body.className = state.dark ? "dark-theme" : "light-theme";

    if (state.fontSize && state.fontSize >= 12 && state.fontSize <= 24) {
      const fs = state.fontSize;
      document.documentElement.style.setProperty("--cand-font-size", fs + "px");
      document.documentElement.style.setProperty("--cand-idx-size", Math.max(10, fs - 3) + "px");
    }

    currentStyleId = stylesInfo.some(s => s.id === state.style) ? state.style : currentStyleId;
    applyStyleClass(currentStyleId);

    const items = state.items || [];
    const cur = state.cur || 0;
    const noIndex = state.noIndex || false;

    while (candList.children.length > items.length) {
      candList.removeChild(candList.lastChild);
    }

    items.forEach((item, idx) => {
      let el = candList.children[idx];
      if (!el) {
        el = document.createElement("div");
        candList.appendChild(el);
      }
      el.className = "cand-item" + (idx === cur ? " active" : "");
      el.onclick = () => pickIndex(idx);
      el.textContent = "";

      if (!noIndex) {
        const spanIdx = document.createElement("span");
        spanIdx.className = "cand-idx";
        spanIdx.textContent = currentStyleId === 8 ? "[" + (idx + 1) + "]" : (idx + 1) + ".";
        el.appendChild(spanIdx);
      }

      const spanText = document.createElement("span");
      spanText.className = "cand-text";
      spanText.textContent = item;
      spanText.setAttribute("data-t", item);
      el.appendChild(spanText);
    });

    if (state.pages > 1) {
      const curPage = (state.page || 0) + 1;
      candPager.textContent = curPage + "/" + state.pages + " ❯";
      candPager.style.display = "block";
    } else {
      candPager.textContent = "";
      candPager.style.display = "none";
    }

    const pageNow = state.page || 0;
    if (pageNow !== lastPage && state.pages > 1) {
      // 翻页时瞬间复位高亮过渡，杜绝上一页位置残留产生歪斜错觉
      hl.style.transition = "none";
      moveHighlight();
      void hl.offsetWidth;
      hl.style.transition = "";

      candPager.classList.remove("turn");
      void candPager.offsetWidth;
      candPager.classList.add("turn");
      // 翻页文字入场：逐项错峰 28ms，风格由各预设的 .cand-list.turn 规则决定
      candList.classList.remove("turn");
      void candList.offsetWidth;
      Array.prototype.forEach.call(candList.children, (el, i) => {
        el.style.animationDelay = (i * 28) + "ms";
      });
      candList.classList.add("turn");
      
      // 动画入场结束后再次校准一次
      setTimeout(moveHighlight, 50);
      setTimeout(moveHighlight, 320);
    }
    lastPage = pageNow;

    // 按键联动：拼音长度增长视为一次按键，触发当前预设的专属按键特效
    const compNow = state.comp || "";
    if (compNow.length !== (window.__lastCompLen || 0)) {
      window.__lastCompLen = compNow.length;
      stage.classList.remove("keyhit");
      void stage.offsetWidth;
      stage.classList.add("keyhit");
    }

    moveHighlight();
    reportSize();
  }
