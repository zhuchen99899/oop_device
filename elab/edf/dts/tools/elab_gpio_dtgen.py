#!/usr/bin/env python3
"""Parse the small eLab board DTS subset and emit an X-Macro header.

This is deliberately not a complete Devicetree compiler.  It supports only
the syntax needed by eLab GPIO/PWM controllers and their consumers.
"""

from __future__ import annotations

import argparse
import dataclasses
import json
import re
import sys
from pathlib import Path
from typing import Any


class DtError(RuntimeError):
    """An input error with a source location suitable for build output."""


@dataclasses.dataclass(frozen=True)
class Token:
    """One immutable lexical token from the DTS source."""

    kind: str
    value: str
    line: int
    column: int


@dataclasses.dataclass(frozen=True)
class Reference:
    """A DTS phandle reference such as ``&gpioe``."""

    label: str


@dataclasses.dataclass
class Node:
    """Minimal DTS syntax-tree node."""

    name: str
    label: str | None
    line: int
    properties: dict[str, Any] = dataclasses.field(default_factory=dict)
    children: list["Node"] = dataclasses.field(default_factory=list)


@dataclasses.dataclass(frozen=True)
class GpioController:
    """Validated controller data consumed by the C code generator."""

    label: str
    c_id: str
    c_port: str
    ngpios: int
    sleep_analog_mask: int


@dataclasses.dataclass(frozen=True)
class GpioSpec:
    """Validated GPIO consumer descriptor without runtime direction flags."""

    label: str
    controller: str
    pin: int
    active: str
    drive: str
    bias: str
    speed: str


@dataclasses.dataclass(frozen=True)
class Led:
    """Validated LED device backed by a generated GPIO spec."""

    c_id: str
    name: str
    gpio_spec: str
    default_state: str


@dataclasses.dataclass(frozen=True)
class PowerDomain:
    """GPIO-controlled external power domain."""

    c_id: str
    name: str
    gpio_spec: str
    startup_delay_ms: int


@dataclasses.dataclass(frozen=True)
class PwmController:
    """Validated N32 timer used as one eLab PWM controller."""

    label: str
    c_id: str
    c_timer: str
    timer_number: int


@dataclasses.dataclass(frozen=True)
class PwmSpec:
    """One generated PWM output spec and its board pin mux."""

    c_id: str
    controller: str
    channel: int
    period_ns: int
    polarity: str
    output: str
    gpio_controller: str
    c_port: str
    pin: int
    c_alternate: str


@dataclasses.dataclass(frozen=True)
class Light:
    """Validated monochrome light backed by one PWM spec."""

    c_id: str
    name: str
    pwm_spec: str
    power_domain: str | None
    default_enabled: bool
    default_brightness: int


@dataclasses.dataclass(frozen=True)
class Button:
    """One GPIO button device and its selected acquisition backend."""

    c_id: str
    name: str
    gpio_spec: str
    mode: str
    code: int
    debounce_ms: int
    poll_interval_ms: int
    long_press_ms: int
    double_click_ms: int
    wakeup_source: bool
    c_port_source: str
    c_pin_source: str
    c_exti_line: str
    c_irqn: str


@dataclasses.dataclass(frozen=True)
class I2cBus:
    c_id: str
    name: str
    scl: str
    sda: str
    clock: int


@dataclasses.dataclass(frozen=True)
class Ip5389h:
    c_id: str
    name: str
    bus: str
    clock: int
    address: int
    int_gpio: str
    wakeup: bool
    wake_delay_ms: int
    timeout_ms: int
    retries: int
    init: tuple[int, ...]


_TOKEN_RE = re.compile(
    r"(?P<SPACE>[ \t\r\n]+)"
    r"|(?P<LINE_COMMENT>//[^\n]*)"
    r"|(?P<BLOCK_COMMENT>/\*.*?\*/)"
    r"|(?P<DIRECTIVE>/dts-v1/)"
    r"|(?P<STRING>\"(?:\\.|[^\"\\])*\")"
    r"|(?P<NUMBER>0[xX][0-9a-fA-F]+|[0-9]+)"
    r"|(?P<IDENT>[A-Za-z_][A-Za-z0-9_,.+@-]*|/)"
    r"|(?P<PUNCT>[{};=<>:&()])",
    re.DOTALL,
)

_C_IDENTIFIER_RE = re.compile(r"^[A-Za-z_][A-Za-z0-9_]*$")

# Controller labels select matching vendor SDK symbols such as GPIOA/GPIOB.
# Register addresses remain the responsibility of the selected MCU driver.
_STM32F103VC_GPIO_LABELS = {"gpioa", "gpiob", "gpioc", "gpiod", "gpioe"}
_N32WB03X_GPIO_LIMITS = {"gpioa": 7, "gpiob": 14}

# Valid xLed PWM pin routes.  This catches a DTS route that cannot be muxed by
# the N32WB031 before it reaches the C build.
_N32WB03X_PWM_PINS = {
    (3, 1, "normal"): ("gpiob", 4, "GPIO_AF2_TIM3"),
    (3, 2, "normal"): ("gpiob", 5, "GPIO_AF2_TIM3"),
    (1, 3, "normal"): ("gpiob", 2, "GPIO_AF1_TIM1"),
    (1, 1, "normal"): ("gpiob", 0, "GPIO_AF1_TIM1"),
}

# N32WB03x groups multiple physical pins onto eight selectable EXTI lines.
_N32WB03X_EXTI_LINES = {
    ("gpioa", 0): 0, ("gpioa", 1): 0,
    ("gpioa", 2): 1, ("gpioa", 3): 1,
    ("gpioa", 6): 2, ("gpioa", 5): 3, ("gpioa", 4): 6,
    ("gpiob", 0): 0, ("gpiob", 1): 1, ("gpiob", 2): 2,
    ("gpiob", 3): 3, ("gpiob", 4): 4, ("gpiob", 9): 4,
    ("gpiob", 5): 5, ("gpiob", 10): 5, ("gpiob", 11): 5,
    ("gpiob", 6): 6, ("gpiob", 12): 6,
    ("gpiob", 7): 7, ("gpiob", 8): 7, ("gpiob", 13): 7,
}


def _location(source: Path, token: Token) -> str:
    return f"{source}:{token.line}:{token.column}"


def tokenize(text: str, source: Path) -> list[Token]:
    """Convert source text into the limited token set understood below."""

    tokens: list[Token] = []
    offset = 0
    line = 1
    column = 1
    while offset < len(text):
        match = _TOKEN_RE.match(text, offset)
        if match is None:
            raise DtError(f"{source}:{line}:{column}: unexpected character")
        value = match.group(0)
        kind = match.lastgroup
        assert kind is not None
        if kind not in {"SPACE", "LINE_COMMENT", "BLOCK_COMMENT"}:
            if kind == "PUNCT":
                kind = value
            tokens.append(Token(kind, value, line, column))
        newline_count = value.count("\n")
        if newline_count:
            line += newline_count
            column = len(value) - value.rfind("\n")
        else:
            column += len(value)
        offset = match.end()
    tokens.append(Token("EOF", "", line, column))
    return tokens


class Parser:
    """Recursive-descent parser for nodes, scalar properties and cell lists."""

    def __init__(self, tokens: list[Token], source: Path):
        self.tokens = tokens
        self.source = source
        self.index = 0

    def current(self) -> Token:
        return self.tokens[self.index]

    def accept(self, kind: str) -> Token | None:
        if self.current().kind != kind:
            return None
        token = self.current()
        self.index += 1
        return token

    def expect(self, kind: str) -> Token:
        token = self.accept(kind)
        if token is None:
            current = self.current()
            raise DtError(
                f"{_location(self.source, current)}: expected {kind}, "
                f"got {current.kind}"
            )
        return token

    def parse(self) -> Node:
        if self.accept("DIRECTIVE") is not None:
            self.expect(";")
        name = self.expect("IDENT")
        if name.value != "/":
            raise DtError(f"{_location(self.source, name)}: root node must be /")
        root = self.parse_node(name, None)
        self.accept(";")
        self.expect("EOF")
        return root

    def parse_node(self, name: Token, label: str | None) -> Node:
        node = Node(name.value, label, name.line)
        self.expect("{")
        while self.current().kind != "}":
            self.parse_statement(node)
        self.expect("}")
        return node

    def parse_statement(self, parent: Node) -> None:
        first = self.expect("IDENT")
        label: str | None = None
        if self.accept(":") is not None:
            label = first.value
            first = self.expect("IDENT")
        if self.current().kind == "{":
            child = self.parse_node(first, label)
            self.expect(";")
            parent.children.append(child)
            return
        if label is not None:
            raise DtError(
                f"{_location(self.source, first)}: a property cannot have a label"
            )
        if first.value in parent.properties:
            raise DtError(
                f"{_location(self.source, first)}: duplicate property "
                f"{first.value!r}"
            )
        if self.accept(";") is not None:
            parent.properties[first.value] = True
            return
        self.expect("=")
        parent.properties[first.value] = self.parse_value()
        self.expect(";")

    def parse_value(self) -> Any:
        string = self.accept("STRING")
        if string is not None:
            # DTS strings use the same escape spelling needed by JSON strings.
            return json.loads(string.value)
        number = self.accept("NUMBER")
        if number is not None:
            return int(number.value, 0)
        if self.accept("<") is not None:
            cells: list[Any] = []
            while self.current().kind != ">":
                if self.accept("&") is not None:
                    cells.append(Reference(self.expect("IDENT").value))
                elif self.current().kind == "NUMBER":
                    cells.append(int(self.expect("NUMBER").value, 0))
                elif self.current().kind == "IDENT":
                    cells.append(self.parse_cell_identifier())
                else:
                    current = self.current()
                    raise DtError(
                        f"{_location(self.source, current)}: invalid cell value"
                    )
            self.expect(">")
            return tuple(cells)
        current = self.current()
        raise DtError(f"{_location(self.source, current)}: invalid property value")

    def parse_cell_identifier(self) -> int | str:
        """Parse a bare cell identifier or a supported Zephyr-style macro."""

        name = self.expect("IDENT")
        if self.accept("(") is None:
            return name.value
        if name.value not in {"PWM_NSEC", "PWM_HZ"}:
            raise DtError(
                f"{_location(self.source, name)}: unsupported cell macro "
                f"{name.value!r}"
            )
        argument = self.expect("NUMBER")
        self.expect(")")
        value = int(argument.value, 0)
        if name.value == "PWM_NSEC":
            return value
        if value == 0:
            raise DtError(
                f"{_location(self.source, argument)}: PWM_HZ frequency must be positive"
            )
        # Match Zephyr's PWM_HZ(): integer nanoseconds per complete period.
        period_ns = 1000000000 // value
        if period_ns == 0:
            raise DtError(
                f"{_location(self.source, argument)}: PWM_HZ frequency is too high"
            )
        return period_ns


def _walk(node: Node) -> list[Node]:
    nodes = [node]
    for child in node.children:
        nodes.extend(_walk(child))
    return nodes


def _load_bindings(directory: Path) -> dict[str, dict[str, Any]]:
    bindings: dict[str, dict[str, Any]] = {}
    for path in sorted(directory.glob("*.json")):
        try:
            binding = json.loads(path.read_text(encoding="utf-8"))
        except (OSError, json.JSONDecodeError) as error:
            raise DtError(f"cannot read binding {path}: {error}") from error
        compatible = binding.get("compatible")
        if not isinstance(compatible, str):
            raise DtError(f"{path}: binding needs a string compatible")
        if compatible in bindings:
            raise DtError(f"{path}: duplicate binding for {compatible!r}")
        bindings[compatible] = binding
    return bindings


def _value_matches(value: Any, expected: str) -> bool:
    if expected == "string":
        return isinstance(value, str)
    if expected == "boolean":
        return value is True
    if expected == "cells":
        return isinstance(value, tuple) and all(isinstance(v, int) for v in value)
    if expected == "phandle-array":
        return (
            isinstance(value, tuple)
            and len(value) >= 2
            and isinstance(value[0], Reference)
            and all(isinstance(v, int) for v in value[1:])
        )
    if expected == "phandle":
        return (
            isinstance(value, tuple)
            and len(value) == 1
            and isinstance(value[0], Reference)
        )
    return False


def _validate_binding(node: Node, binding: dict[str, Any], source: Path) -> None:
    rules = binding.get("properties", {})
    for name, rule in rules.items():
        if rule.get("required", False) and name not in node.properties:
            raise DtError(f"{source}:{node.line}: missing required property {name!r}")
    if binding.get("additionalProperties") is False:
        unknown = set(node.properties) - set(rules)
        if unknown:
            name = sorted(unknown)[0]
            raise DtError(f"{source}:{node.line}: unsupported property {name!r}")
    for name, value in node.properties.items():
        rule = rules.get(name)
        if rule is None:
            continue
        expected = rule.get("type")
        if not isinstance(expected, str) or not _value_matches(value, expected):
            raise DtError(
                f"{source}:{node.line}: property {name!r} must be {expected}"
            )
        choices = rule.get("enum")
        if choices is not None and value not in choices:
            raise DtError(
                f"{source}:{node.line}: property {name!r} must be one of "
                f"{', '.join(map(str, choices))}"
            )


def _single_cell(node: Node, name: str, source: Path) -> int:
    value = node.properties[name]
    if not isinstance(value, tuple) or len(value) != 1 or not isinstance(value[0], int):
        raise DtError(f"{source}:{node.line}: property {name!r} needs one cell")
    return value[0]


def build_model(
    root: Node, bindings: dict[str, dict[str, Any]], source: Path
) -> tuple[
    list[GpioController], list[GpioSpec], list[Led], list[PowerDomain],
    list[PwmController], list[PwmSpec], list[Light], list[Button],
    list[I2cBus], list[Ip5389h]
]:
    """Validate references and lower the syntax tree into board records."""

    labels: dict[str, Node] = {}
    enabled: list[Node] = []
    def active_nodes(node: Node) -> list[Node]:
        if node.properties.get("status", "okay") != "okay":
            return []
        return [node] + [n for child in node.children for n in active_nodes(child)]
    active_ids = {id(node) for node in active_nodes(root)}
    for node in _walk(root):
        if node.label is not None:
            if not _C_IDENTIFIER_RE.match(node.label):
                raise DtError(f"{source}:{node.line}: invalid C label {node.label!r}")
            if node.label in labels:
                raise DtError(f"{source}:{node.line}: duplicate label {node.label!r}")
            labels[node.label] = node
        if id(node) in active_ids and "compatible" in node.properties:
            enabled.append(node)

    controllers: list[GpioController] = []
    specs: list[GpioSpec] = []
    leds: list[Led] = []
    power_domains: list[PowerDomain] = []
    pwm_controllers: list[PwmController] = []
    pwm_specs: list[PwmSpec] = []
    lights: list[Light] = []
    buttons: list[Button] = []
    i2c_buses: list[I2cBus] = []
    ip5389h: list[Ip5389h] = []
    controller_by_label: dict[str, GpioController] = {}
    pwm_controller_by_label: dict[str, PwmController] = {}
    occupied: set[tuple[str, int]] = set()

    for node in enabled:
        compatible = node.properties["compatible"]
        if not isinstance(compatible, str) or compatible not in bindings:
            raise DtError(f"{source}:{node.line}: no binding for {compatible!r}")
        _validate_binding(node, bindings[compatible], source)
        if compatible not in {"st,stm32f1-gpio", "nationstech,n32wb03x-gpio"}:
            continue
        if compatible == "st,stm32f1-gpio":
            if node.label is None or node.label not in _STM32F103VC_GPIO_LABELS:
                raise DtError(
                    f"{source}:{node.line}: STM32F103VC GPIO label must be gpioa..gpioe"
                )
            pin_limit = 16
        else:
            if node.label is None or node.label not in _N32WB03X_GPIO_LIMITS:
                raise DtError(
                    f"{source}:{node.line}: N32WB03x GPIO label must be gpioa or gpiob"
                )
            pin_limit = _N32WB03X_GPIO_LIMITS[node.label]
        ngpios = _single_cell(node, "ngpios", source)
        if not 1 <= ngpios <= pin_limit:
            raise DtError(
                f"{source}:{node.line}: ngpios must be in 1..{pin_limit}"
            )
        sleep_analog_mask = (
            _single_cell(node, "sleep-analog-mask", source)
            if "sleep-analog-mask" in node.properties
            else 0
        )
        valid_mask = (1 << ngpios) - 1
        if sleep_analog_mask & ~valid_mask:
            raise DtError(
                f"{source}:{node.line}: sleep-analog-mask uses unavailable pins"
            )
        controller = GpioController(
            node.label,
            f"board_{node.label}",
            node.label.upper(),
            ngpios,
            sleep_analog_mask,
        )
        controllers.append(controller)
        controller_by_label[node.label] = controller

    for node in enabled:
        compatible = node.properties["compatible"]
        if compatible != "nationstech,n32wb03x-pwm":
            continue
        if node.label is None:
            raise DtError(f"{source}:{node.line}: PWM controller needs a label")
        timer_number = _single_cell(node, "timer", source)
        if timer_number not in {1, 3}:
            raise DtError(f"{source}:{node.line}: timer must be TIM1 or TIM3")
        if any(item.timer_number == timer_number for item in pwm_controllers):
            raise DtError(f"{source}:{node.line}: TIM{timer_number} is described twice")
        controller = PwmController(
            node.label, f"board_{node.label}", f"TIM{timer_number}", timer_number
        )
        pwm_controllers.append(controller)
        pwm_controller_by_label[node.label] = controller

    for node in enabled:
        compatible = node.properties["compatible"]
        if compatible not in {
            "elab,gpio-pin", "elab,led", "elab,gpio-button",
            "elab,gpio-power-domain"
        }:
            continue
        if node.label is None:
            raise DtError(f"{source}:{node.line}: GPIO spec needs a label")
        cells = node.properties["gpio"]
        assert isinstance(cells, tuple) and isinstance(cells[0], Reference)
        reference = cells[0].label
        controller = controller_by_label.get(reference)
        if controller is None:
            raise DtError(
                f"{source}:{node.line}: GPIO spec references unavailable &{reference}"
            )
        if len(cells) != 2:
            raise DtError(f"{source}:{node.line}: gpio needs <&controller pin>")
        pin = cells[1]
        assert isinstance(pin, int)
        if not 0 <= pin < controller.ngpios:
            raise DtError(
                f"{source}:{node.line}: pin {pin} is outside &{reference}"
            )
        physical_pin = (reference, pin)
        if physical_pin in occupied:
            raise DtError(
                f"{source}:{node.line}: &{reference} pin {pin} is described twice"
            )
        occupied.add(physical_pin)
        drive = node.properties.get("drive", "push-pull")
        bias = node.properties.get("bias", "none")
        speed = node.properties.get("slew-rate", "low")
        spec_id = (f"board_{node.label}_gpio"
                   if compatible in {
                       "elab,led", "elab,gpio-button",
                       "elab,gpio-power-domain"
                   }
                   else node.label)
        specs.append(
            GpioSpec(
                spec_id,
                controller.c_id,
                pin,
                "LOW" if node.properties.get("active-low", False) else "HIGH",
                {"push-pull": "PUSH_PULL", "open-drain": "OPEN_DRAIN"}[drive],
                {"none": "NONE", "pull-up": "UP", "pull-down": "DOWN"}[bias],
                {"low": "LOW", "medium": "MEDIUM", "high": "HIGH"}[speed],
            )
        )
        if compatible == "elab,led":
            leds.append(
                Led(
                    f"board_{node.label}",
                    node.properties.get("label", node.label),
                    spec_id,
                    node.properties.get("default-state", "off").upper(),
                )
            )
        elif compatible == "elab,gpio-power-domain":
            startup_delay_ms = (
                _single_cell(node, "startup-delay-ms", source)
                if "startup-delay-ms" in node.properties else 0
            )
            if not 0 <= startup_delay_ms <= 0xFFFF:
                raise DtError(
                    f"{source}:{node.line}: startup-delay-ms must fit uint16_t"
                )
            power_domains.append(PowerDomain(
                f"board_{node.label}",
                node.properties.get("label", node.label),
                spec_id,
                startup_delay_ms,
            ))
        elif compatible == "elab,gpio-button":
            mode = node.properties.get("mode", "interrupt")
            wakeup_source = node.properties.get("wakeup-source", False)
            if wakeup_source and mode != "interrupt":
                raise DtError(
                    f"{source}:{node.line}: a wakeup-source button must use interrupt mode"
                )
            if wakeup_source and ((controller.sleep_analog_mask & (1 << pin)) != 0):
                raise DtError(
                    f"{source}:{node.line}: wakeup button pin is in sleep-analog-mask"
                )
            debounce_ms = _single_cell(node, "debounce-interval-ms", source)
            poll_interval_ms = _single_cell(node, "poll-interval-ms", source)
            long_press_ms = _single_cell(node, "long-press-ms", source)
            double_click_ms = _single_cell(node, "double-click-ms", source)
            code = _single_cell(node, "code", source)
            if debounce_ms <= 0 or poll_interval_ms <= 0:
                raise DtError(
                    f"{source}:{node.line}: button intervals must be positive"
                )
            if not 0 <= long_press_ms <= 0xFFFF or not 0 <= double_click_ms <= 0xFFFF:
                raise DtError(
                    f"{source}:{node.line}: button gesture times must fit uint16_t"
                )
            route = _N32WB03X_EXTI_LINES.get((reference, pin))
            if mode == "interrupt" and route is None:
                raise DtError(
                    f"{source}:{node.line}: &{reference} pin {pin} has no N32WB03x EXTI route"
                )
            exti_line = route if route is not None else 0
            irqn = ("EXTI0_1_IRQn" if exti_line <= 1 else
                    "EXTI2_3_IRQn" if exti_line <= 3 else
                    "EXTI4_12_IRQn")
            buttons.append(Button(
                f"board_{node.label}",
                node.properties.get("label", node.label),
                spec_id,
                mode.upper(), code, debounce_ms, poll_interval_ms,
                long_press_ms, double_click_ms, wakeup_source,
                f"{reference.upper()}_PORT_SOURCE",
                f"GPIO_PIN_SOURCE{pin}",
                f"EXTI_LINE{exti_line}" if mode == "interrupt" else "0U",
                irqn if mode == "interrupt" else "0",
            ))

    used_pwm_channels: set[tuple[str, int, str]] = set()
    power_domain_by_label = {
        domain.c_id.removeprefix("board_"): domain
        for domain in power_domains
    }
    for node in enabled:
        if node.properties["compatible"] != "elab,pwm-light":
            continue
        if node.label is None:
            raise DtError(f"{source}:{node.line}: PWM light needs a label")

        pwm = node.properties["pwm"]
        assert isinstance(pwm, tuple) and isinstance(pwm[0], Reference)
        if len(pwm) != 2:
            raise DtError(f"{source}:{node.line}: pwm needs <&controller channel>")
        pwm_controller = pwm_controller_by_label.get(pwm[0].label)
        if pwm_controller is None:
            raise DtError(
                f"{source}:{node.line}: PWM light references unavailable &{pwm[0].label}"
            )
        channel = pwm[1]
        assert isinstance(channel, int)
        if not 1 <= channel <= 4:
            raise DtError(f"{source}:{node.line}: PWM channel must be in 1..4")

        gpio = node.properties["gpio"]
        assert isinstance(gpio, tuple) and isinstance(gpio[0], Reference)
        if len(gpio) != 2:
            raise DtError(f"{source}:{node.line}: gpio needs <&controller pin>")
        gpio_controller = controller_by_label.get(gpio[0].label)
        if gpio_controller is None:
            raise DtError(
                f"{source}:{node.line}: PWM light references unavailable &{gpio[0].label}"
            )
        pin = gpio[1]
        assert isinstance(pin, int)
        if not 0 <= pin < gpio_controller.ngpios:
            raise DtError(f"{source}:{node.line}: pin {pin} is outside &{gpio[0].label}")

        output = node.properties.get("output", "normal")
        route = _N32WB03X_PWM_PINS.get(
            (pwm_controller.timer_number, channel, output)
        )
        if route is None or (gpio[0].label, pin) != route[:2]:
            expected = "unsupported"
            if route is not None:
                expected = f"&{route[0]} pin {route[1]}"
            raise DtError(
                f"{source}:{node.line}: TIM{pwm_controller.timer_number} CH{channel} "
                f"{output} must use {expected}"
            )

        physical_pin = (gpio[0].label, pin)
        if physical_pin in occupied:
            raise DtError(
                f"{source}:{node.line}: &{gpio[0].label} pin {pin} is described twice"
            )
        occupied.add(physical_pin)
        channel_key = (pwm_controller.label, channel, output)
        if channel_key in used_pwm_channels:
            raise DtError(f"{source}:{node.line}: PWM output is described twice")
        used_pwm_channels.add(channel_key)

        period_ns = _single_cell(node, "period-ns", source)
        if period_ns <= 0:
            raise DtError(f"{source}:{node.line}: period-ns must be positive")
        brightness = (
            _single_cell(node, "default-brightness", source)
            if "default-brightness" in node.properties else 100
        )
        if not 0 <= brightness <= 100:
            raise DtError(f"{source}:{node.line}: default-brightness must be in 0..100")
        pwm_spec_id = f"board_{node.label}_pwm"
        pwm_specs.append(PwmSpec(
            pwm_spec_id, pwm_controller.c_id, channel, period_ns,
            node.properties.get("polarity", "normal").upper(),
            output.upper(), gpio_controller.c_id, gpio_controller.c_port,
            pin, route[2]
        ))
        power_domain: str | None = None
        if "power-domains" in node.properties:
            domain_cells = node.properties["power-domains"]
            assert (isinstance(domain_cells, tuple) and
                    isinstance(domain_cells[0], Reference))
            domain = power_domain_by_label.get(domain_cells[0].label)
            if domain is None:
                raise DtError(
                    f"{source}:{node.line}: light references unavailable "
                    f"power domain &{domain_cells[0].label}"
                )
            power_domain = domain.name
        lights.append(Light(
            f"board_{node.label}", node.properties.get("label", node.label),
            pwm_spec_id, power_domain,
            node.properties.get("default-state", "off") == "on",
            brightness
        ))

    if not controllers:
        raise DtError(f"{source}: no enabled supported GPIO controller")
    # New GPIO consumers use the same pin ownership registry as PWM/buttons.
    def gpio_spec(node: Node, prop: str, suffix: str, drive: str) -> GpioSpec:
        cells = node.properties[prop]
        if len(cells) != 2 or not isinstance(cells[0], Reference):
            raise DtError(f"{source}:{node.line}: {prop} needs <&controller pin>")
        ctrl = controller_by_label.get(cells[0].label)
        pin = cells[1]
        if ctrl is None or not isinstance(pin, int) or not 0 <= pin < ctrl.ngpios:
            raise DtError(f"{source}:{node.line}: invalid or unavailable {prop}")
        if (ctrl.label, pin) in occupied:
            raise DtError(f"{source}:{node.line}: &{ctrl.label} pin {pin} is described twice")
        occupied.add((ctrl.label, pin))
        spec = GpioSpec(f"board_{node.label}_{suffix}", ctrl.c_id, pin,
                        "HIGH", drive, "NONE", "LOW")
        specs.append(spec)
        return spec

    for node in enabled:
        if node.properties["compatible"] != "elab,i2c-gpio":
            continue
        if node.label is None:
            raise DtError(f"{source}:{node.line}: I2C bus needs a label")
        clock = _single_cell(node, "clock-frequency", source)
        if not 1000 <= clock <= 200000:
            raise DtError(f"{source}:{node.line}: I2C clock must be 1000..200000 Hz")
        scl = gpio_spec(node, "scl-gpios", "scl", "OPEN_DRAIN")
        sda = gpio_spec(node, "sda-gpios", "sda", "OPEN_DRAIN")
        i2c_buses.append(I2cBus(f"board_{node.label}",
            node.properties.get("label", node.label), scl.label, sda.label, clock))

    used_exti_lines: dict[str, str] = {}
    for button in buttons:
        if button.mode != "INTERRUPT":
            continue
        previous = used_exti_lines.get(button.c_exti_line)
        if previous is not None:
            raise DtError(
                f"{source}: buttons {previous!r} and {button.name!r} share "
                f"{button.c_exti_line}; N32WB03x can select only one source"
            )
        used_exti_lines[button.c_exti_line] = button.name
    addresses: set[tuple[str, int]] = set()
    for node in enabled:
        if node.properties["compatible"] != "injoinic,ip5389h":
            continue
        if node.label is None:
            raise DtError(f"{source}:{node.line}: IP5389H needs a label")
        ref = node.properties["bus"][0].label
        bus = next((b for b in i2c_buses if b.c_id == f"board_{ref}"), None)
        if bus is None:
            raise DtError(f"{source}:{node.line}: unavailable I2C bus &{ref}")
        addr = _single_cell(node, "reg", source)
        if not 0x70 <= addr <= 0x75:
            raise DtError(f"{source}:{node.line}: IP5389H needs a 7-bit address 0x70..0x75")
        if (bus.name, addr) in addresses:
            raise DtError(f"{source}:{node.line}: duplicate I2C address")
        addresses.add((bus.name, addr))
        irq = gpio_spec(node, "int-gpios", "int", "PUSH_PULL")
        ctrl = next(c for c in controllers if c.c_id == irq.controller)
        route = _N32WB03X_EXTI_LINES.get((ctrl.label, irq.pin))
        if route is None:
            raise DtError(f"{source}:{node.line}: INT has no N32WB03x EXTI route")
        line = f"EXTI_LINE{route}"
        if line in used_exti_lines:
            raise DtError(f"{source}:{node.line}: INT shares {line} with {used_exti_lines[line]}")
        used_exti_lines[line] = node.label
        wakeup = node.properties.get("wakeup-source", False)
        if wakeup and ctrl.sleep_analog_mask & (1 << irq.pin):
            raise DtError(f"{source}:{node.line}: wakeup INT is in sleep-analog-mask")
        delay = _single_cell(node, "wakeup-delay-ms", source)
        timeout = _single_cell(node, "transfer-timeout-ms", source)
        retries = _single_cell(node, "retries", source)
        if not 100 <= delay <= 1000 or not 1 <= timeout <= 1000 or not 1 <= retries <= 3:
            raise DtError(f"{source}:{node.line}: invalid wakeup delay, timeout or retries")
        init = node.properties["init-sequence"]
        if not init or len(init) % 3 or len(init) > 96:
            raise DtError(f"{source}:{node.line}: init-sequence needs 1..32 reg/mask/value triples")
        for reg, mask, value in zip(init[0::3], init[1::3], init[2::3]):
            if not (0 <= reg <= 0x0e or 0x21 <= reg <= 0x2d) or not 1 <= mask <= 255 or not 0 <= value <= 255 or value & ~mask:
                raise DtError(f"{source}:{node.line}: invalid init-sequence triple")
        ip5389h.append(Ip5389h(f"board_{node.label}",
            node.properties.get("label", node.label), bus.name, bus.clock,
            addr, irq.label, wakeup, delay, timeout, retries, init))
    return (controllers, specs, leds, power_domains, pwm_controllers,
            pwm_specs, lights, buttons, i2c_buses, ip5389h)


def _foreach(name: str, rows: list[str]) -> list[str]:
    if not rows:
        return [f"#define {name}(F)", ""]
    output = [f"#define {name}(F) \\"]
    for index, row in enumerate(rows):
        suffix = " \\" if index + 1 < len(rows) else ""
        output.append(f"    {row}{suffix}")
    output.append("")
    return output


def _device_topological_order(
    controllers: list[GpioController],
    specs: list[GpioSpec],
    leds: list[Led],
    power_domains: list[PowerDomain],
    pwm_controllers: list[PwmController],
    pwm_specs: list[PwmSpec],
    lights: list[Light],
    buttons: list[Button],
    i2c_buses: list[I2cBus],
    ip5389h: list[Ip5389h],
) -> list[str]:
    """Return provider-first device names for static PM metadata."""

    gpio_by_id = {item.c_id: item.label for item in controllers}
    gpio_spec_by_id = {item.label: item for item in specs}
    pwm_by_id = {item.c_id: item.label for item in pwm_controllers}
    pwm_spec_by_id = {item.c_id: item for item in pwm_specs}

    # Dict insertion order gives a deterministic order for independent nodes.
    dependencies: dict[str, list[str]] = {}

    def add_device(name: str, required: list[str]) -> None:
        if name in dependencies:
            raise DtError(f"duplicate generated device name {name!r}")
        dependencies[name] = list(dict.fromkeys(required))

    for item in controllers:
        add_device(item.label, [])
    for item in power_domains:
        gpio = gpio_spec_by_id[item.gpio_spec]
        add_device(item.name, [gpio_by_id[gpio.controller]])
    for item in pwm_controllers:
        required = [
            gpio_by_id[spec.gpio_controller]
            for spec in pwm_specs if spec.controller == item.c_id
        ]
        add_device(item.label, required)
    for item in leds:
        gpio = gpio_spec_by_id[item.gpio_spec]
        add_device(item.name, [gpio_by_id[gpio.controller]])
    for item in buttons:
        gpio = gpio_spec_by_id[item.gpio_spec]
        add_device(item.name, [gpio_by_id[gpio.controller]])
    for item in lights:
        pwm = pwm_spec_by_id[item.pwm_spec]
        required = [pwm_by_id[pwm.controller]]
        if item.power_domain is not None:
            required.append(item.power_domain)
        add_device(item.name, required)
    for item in i2c_buses:
        add_device(item.name, [gpio_by_id[gpio_spec_by_id[item.scl].controller],
                               gpio_by_id[gpio_spec_by_id[item.sda].controller]])
    for item in ip5389h:
        add_device(item.name + ".i2c", [item.bus])
        add_device(item.name, [item.name + ".i2c",
                              gpio_by_id[gpio_spec_by_id[item.int_gpio].controller]])

    for name, required in dependencies.items():
        missing = [provider for provider in required if provider not in dependencies]
        if missing:
            raise DtError(
                f"generated device {name!r} depends on missing device {missing[0]!r}"
            )

    order: list[str] = []
    emitted: set[str] = set()
    while len(order) < len(dependencies):
        progress = False
        for name, required in dependencies.items():
            if name in emitted or not all(item in emitted for item in required):
                continue
            order.append(name)
            emitted.add(name)
            progress = True
        if not progress:
            remaining = [name for name in dependencies if name not in emitted]
            raise DtError(
                "generated device dependency cycle: " + ", ".join(remaining)
            )
    return order


def generate_header(
    controllers: list[GpioController],
    specs: list[GpioSpec],
    leds: list[Led],
    power_domains: list[PowerDomain],
    pwm_controllers: list[PwmController],
    pwm_specs: list[PwmSpec],
    lights: list[Light],
    buttons: list[Button],
    i2c_buses: list[I2cBus],
    ip5389h: list[Ip5389h],
    source: Path,
) -> str:
    """Emit hardware-neutral X-Macro rows consumed by the board backend."""

    controller_rows = []
    for item in controllers:
        mask = (1 << item.ngpios) - 1
        controller_rows.append(
            f'F({item.c_id}, "{item.label}", {item.c_port}, '
            f'0x{mask:04X}U, 0x{item.sleep_analog_mask:04X}U)'
        )
    spec_rows = [
        f"F({item.label}, {item.controller}, {item.pin}U, {item.active}, "
        f"{item.drive}, {item.bias}, {item.speed})"
        for item in specs
    ]
    led_rows = [
        f'F({item.c_id}, "{item.name}", {item.gpio_spec}, '
        f'ELAB_LED_DEFAULT_{item.default_state})'
        for item in leds
    ]
    power_domain_rows = [
        f'F({item.c_id}, "{item.name}", {item.gpio_spec}, '
        f'{item.startup_delay_ms}U)'
        for item in power_domains
    ]
    pwm_controller_rows = [
        f'F({item.c_id}, "{item.label}", {item.c_timer}, 0x001EU)'
        for item in pwm_controllers
    ]
    pwm_spec_rows = [
        f"F({item.c_id}, {item.controller}, {item.channel}U, {item.period_ns}U, "
        f"{item.polarity}, {item.output}, {item.gpio_controller}, "
        f"{item.c_port}, {item.pin}U, "
        f"{item.c_alternate})"
        for item in pwm_specs
    ]
    light_rows = [
        f'F({item.c_id}, "{item.name}", {item.pwm_spec}, '
        f'{chr(34) + item.power_domain + chr(34) if item.power_domain is not None else "NULL"}, '
        f'{str(item.default_enabled).lower()}, {item.default_brightness}U)'
        for item in lights
    ]
    button_rows = [
        f'F({item.c_id}, "{item.name}", {item.gpio_spec}, {item.mode}, '
        f'{item.code}U, {item.debounce_ms}U, {item.poll_interval_ms}U, '
        f'{item.long_press_ms}U, {item.double_click_ms}U, '
        f'{str(item.wakeup_source).lower()})'
        for item in buttons
    ]
    device_order = _device_topological_order(
        controllers, specs, leds, power_domains, pwm_controllers,
        pwm_specs, lights, buttons, i2c_buses, ip5389h
    )
    device_order_rows = [f'F("{name}")' for name in device_order]
    lines = [
        "#ifndef ELAB_EDF_GPIO_DT_GENERATED_H",
        "#define ELAB_EDF_GPIO_DT_GENERATED_H",
        "",
        f"/* Generated from {source.name}; do not edit. */",
        f"#define ELAB_DT_GPIO_CONTROLLER_COUNT {len(controllers)}U",
        f"#define ELAB_DT_GPIO_SPEC_COUNT {len(specs)}U",
        f"#define ELAB_DT_LED_COUNT {len(leds)}U",
        f"#define ELAB_DT_POWER_DOMAIN_COUNT {len(power_domains)}U",
        f"#define ELAB_DT_PWM_CONTROLLER_COUNT {len(pwm_controllers)}U",
        f"#define ELAB_DT_PWM_SPEC_COUNT {len(pwm_specs)}U",
        f"#define ELAB_DT_LIGHT_COUNT {len(lights)}U",
        f"#define ELAB_DT_BUTTON_COUNT {len(buttons)}U",
        f"#define ELAB_DT_I2C_GPIO_COUNT {len(i2c_buses)}U",
        f"#define ELAB_DT_IP5389H_COUNT {len(ip5389h)}U",
        f"#define ELAB_DT_DEVICE_ORDER_COUNT {len(device_order)}U",
        "",
    ]
    lines.extend(_foreach("ELAB_DT_GPIO_CONTROLLER_FOREACH", controller_rows))
    lines.extend(_foreach("ELAB_DT_GPIO_SPEC_FOREACH", spec_rows))
    lines.extend(_foreach("ELAB_DT_LED_FOREACH", led_rows))
    lines.extend(_foreach("ELAB_DT_POWER_DOMAIN_FOREACH", power_domain_rows))
    lines.extend(_foreach("ELAB_DT_PWM_CONTROLLER_FOREACH", pwm_controller_rows))
    lines.extend(_foreach("ELAB_DT_PWM_SPEC_FOREACH", pwm_spec_rows))
    lines.extend(_foreach("ELAB_DT_LIGHT_FOREACH", light_rows))
    lines.extend(_foreach("ELAB_DT_BUTTON_FOREACH", button_rows))
    lines.extend(_foreach("ELAB_DT_I2C_GPIO_FOREACH", [
        f'F({b.c_id}, "{b.name}", {b.scl}, {b.sda}, {b.clock}U)'
        for b in i2c_buses]))
    for chip in ip5389h:
        lines.extend(_foreach(f"ELAB_DT_{chip.c_id.upper()}_INIT", [
            f"F(0x{r:02X}U, 0x{m:02X}U, 0x{v:02X}U)"
            for r, m, v in zip(chip.init[0::3], chip.init[1::3], chip.init[2::3])]))
    lines.extend(_foreach("ELAB_DT_IP5389H_FOREACH", [
        f'F({c.c_id}, "{c.name}", "{c.bus}", {c.clock}U, '
        f'0x{c.address:02X}U, {c.int_gpio}, {str(c.wakeup).lower()}, '
        f'{c.wake_delay_ms}U, {c.timeout_ms}U, {c.retries}U, '
        f'ELAB_DT_{c.c_id.upper()}_INIT)' for c in ip5389h]))
    lines.extend(_foreach("ELAB_DT_DEVICE_ORDER_FOREACH", device_order_rows))
    lines.extend(["#endif /* ELAB_EDF_GPIO_DT_GENERATED_H */", ""])
    return "\n".join(lines)


def _write_if_changed(path: Path, content: str) -> bool:
    old = path.read_text(encoding="utf-8") if path.exists() else None
    if old == content:
        return False
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(content, encoding="utf-8", newline="\n")
    return True


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("dts", type=Path, help="input board DTS")
    parser.add_argument("-o", "--output", type=Path, required=True)
    parser.add_argument(
        "--bindings",
        type=Path,
        default=Path(__file__).resolve().parent.parent / "bindings",
    )
    parser.add_argument("--check", action="store_true", help="fail if output is stale")
    args = parser.parse_args(argv)
    try:
        text = args.dts.read_text(encoding="utf-8")
        root = Parser(tokenize(text, args.dts), args.dts).parse()
        model = build_model(root, _load_bindings(args.bindings), args.dts)
        generated = generate_header(*model, args.dts)
        if args.check:
            if not args.output.exists() or args.output.read_text(encoding="utf-8") != generated:
                raise DtError(f"{args.output}: generated file is stale")
            print(f"GPIO DTS check successful: {args.output}")
            return 0
        changed = _write_if_changed(args.output, generated)
        state = "updated" if changed else "unchanged"
        print(f"GPIO DTS generation successful ({state}): {args.output}")
        return 0
    except (OSError, DtError) as error:
        print(f"error: {error}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    raise SystemExit(main())
