.. include:: replace.txt
.. highlight:: cpp

.. _Propagation:

Propagation
===========

.. heading hierarchy:
   ============= Chapter
   ------------- Section (#.#)
   ~~~~~~~~~~~~~ Subsection (#.#.#)
   ^^^^^^^^^^^^^ Paragraph (no number)

The |ns3| ``propagation`` module defines two generic interfaces, namely :cpp:class:`PropagationLossModel`
and :cpp:class:`PropagationDelayModel`, to model respectively the propagation loss and the propagation delay.

Scope and Limitations
---------------------

**Current Support**

- A wide range of propagation loss models (Friis, Two-Ray Ground, Log-Distance, Nakagami, etc.) covering free-space, empirical, and stochastic channel conditions

- Propagation delay modeling including constant speed and random variable-based delay models

- Frequency-dependent propagation loss models for different simulation scenarios

- Support for spectrum-aware propagation loss calculations

- Compatibility with both PHY and channel modules in |ns3|


**Current Limitations**

- Some empirical models may have limited validity outside their intended environments

- Computational cost can increase significantly when using complex models with large node counts

- Limited built-in support for site-specific or ray-tracing–based propagation models

- Integration with terrain and obstacle-aware models requires external tools or extensions


PropagationLossModel
--------------------

Propagation loss models calculate the Rx signal power considering the Tx signal power and the
mutual Rx and Tx antennas positions.

A propagation loss model can be "chained" to another one, making a list. The final Rx power
takes into account all the chained models. In this way one can use a slow fading and a fast
fading model (for example), or model separately different fading effects.

The following propagation loss models are implemented:

**Simple Range Models**

- FriisPropagationLossModel
- TwoRayGroundPropagationLossModel
- LogDistancePropagationLossModel
- ThreeLogDistancePropagationLossModel
- RangePropagationLossModel

**Fading Models**

- NakagamiPropagationLossModel
- JakesPropagationLossModel

**Abstract Models**

- FixedRssLossModel
- RandomPropagationLossModel
- MatrixPropagationLossModel

**Macro and Standard Models**

- Cost231PropagationLossModel
- OkumuraHataPropagationLossModel
- Kun2600MhzPropagationLossModel
- ItuR1411LosPropagationLossModel
- ItuR1411NlosOverRooftopPropagationLossModel
- ThreeGppPropagationLossModel
   - ThreeGppRMaPropagationLossModel
   - ThreeGppUMaPropagationLossModel
   - ThreeGppUmiStreetCanyonPropagationLossModel
   - ThreeGppIndoorOfficePropagationLossModel
   - ThreeGppNTNDenseUrbanPropagationLossModel
   - ThreeGppNTNUrbanPropagationLossModel
   - ThreeGppNTNSuburbanPropagationLossModel
   - ThreeGppNTNRuralPropagationLossModel

Other models could be available thanks to other modules, e.g., the ``building`` module.

Each ofT the available propagation loss models of ns-3 is explained in
one of the following subsections.

FriisPropagationLossModel
~~~~~~~~~~~~~~~~~~~~~~~~~

This model implements the Friis propagation loss model. This model was first described in the work of H.T. [1]_.
The original equation was described as:

.. math::

  \frac{P_r}{P_t} = \frac{A_r A_t}{d^2\lambda^2}

with the following equation for the case of an isotropic antenna with no heat loss:

.. math::

  A_{isotr.} = \frac{\lambda^2}{4\pi}

The final equation becomes:

.. math::

  \frac{P_r}{P_t} = \frac{\lambda^2}{(4 \pi d)^2}

Modern extensions to this original equation are:

.. math::

  P_r = \frac{P_t G_t G_r \lambda^2}{(4 \pi d)^2 L}

With:

  :math:`P_t` : transmission power (W)

  :math:`P_r` : reception power (W)

  :math:`G_t` : transmission gain (unit-less)

  :math:`G_r` : reception gain (unit-less)

  :math:`\lambda` : wavelength (m)

  :math:`d` : distance (m)

  :math:`L` : system loss (unit-less)

In the implementation, :math:`\lambda` is calculated as
:math:`\frac{C}{f}`, where :math:`C = 299792458` m/s is the speed of light in
vacuum, and :math:`f` is the frequency in Hz which can be configured by
the user via the Frequency attribute.

The Friis model is valid only for propagation in free space within
the so-called far field region, which can be considered
approximately as the region for :math:`d > 3 \lambda`.
The model will still return a value for :math:`d < 3 \lambda`, as
doing so (rather than triggering a fatal error) is practical for
many simulation scenarios. However, we stress that the values
obtained in such conditions shall not be considered realistic.

Related with this issue, we note that the Friis formula is
undefined for :math:`d = 0`, and results in
:math:`P_r > P_t` for :math:`d < \lambda / 2 \sqrt{\pi}`.

Both these conditions occur outside of the far field region, so in
principle the Friis model shall not be used in these conditions.
In practice, however, Friis is often used in scenarios where accurate
propagation modeling is not deemed important, and values of
:math:`d = 0` can occur.

To allow practical use of the model in such
scenarios, we have to 1) return some value for :math:`d = 0`, and
2) avoid large discontinuities in propagation loss values (which
could lead to artifacts such as bogus capture effects which are
much worse than inaccurate propagation loss values). The two issues
are conflicting, as, according to the Friis formula,
:math:`\lim_{d \to 0}  P_r = +\infty`;
so if, for :math:`d = 0`, we use a fixed loss value, we end up with an infinitely large
discontinuity, which as we discussed can cause undesirable
simulation artifacts.

To avoid these artifact, this implementation of the Friis model
provides an attribute called MinLoss which allows to specify the
minimum total loss (in dB) returned by the model. This is used in
such a way that
:math:`P_r` continuously increases for :math:`d \to 0`, until
MinLoss is reached, and then stay constant; this allow to
return a value for :math:`d = 0` and at the same time avoid
discontinuities. The model won't be much realistic, but at least
the simulation artifacts discussed before are avoided. The default value of
MinLoss is 0 dB, which means that by default the model will return
:math:`P_r = P_t` for :math:`d <= \lambda / 2 \sqrt{\pi}`.
We note that this value of :math:`d` is outside of the far field
region, hence the validity of the model in the far field region is
not affected.


TwoRayGroundPropagationLossModel
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

This model implements a Two-Ray Ground propagation loss model ported from NS2

The Two-ray ground reflection model uses the formula

.. math::

  P_r = \frac{P_t * G_t * G_r * (H_t^2 * H_r^2)}{d^4 * L}

The original equation in Rappaport's book assumes :math:`L = 1`.
To be consistent with the free space equation, :math:`L` is added here.

:math:`H_t` and :math:`H_r` are set at the respective nodes :math:`z` coordinate plus a model parameter
set via SetHeightAboveZ.

The two-ray model does not give a good result for short distances, due to the
oscillation caused by constructive and destructive combination of the two
rays. Instead the Friis free-space model is used for small distances.

The crossover distance, below which Friis is used, is calculated as follows:

.. math::

  dCross = \frac{(4 * \pi * H_t * H_r)}{\lambda}

In the implementation,  :math:`\lambda` is calculated as
:math:`\frac{C}{f}`, where :math:`C = 299792458` m/s is the speed of light in
vacuum, and :math:`f` is the frequency in Hz which can be configured by
the user via the Frequency attribute.


LogDistancePropagationLossModel
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

This model implements a log distance propagation model.

The reception power is calculated with a so-called
log-distance propagation model:

.. math::

  L = L_0 + 10 n \log(\frac{d}{d_0})

where:

  :math:`n` : the path loss distance exponent

  :math:`d_0` : reference distance (m)

  :math:`L_0` : path loss at reference distance (dB)

  :math:`d` :  - distance (m)

  :math:`L` : path loss (dB)

When the path loss is requested at a distance smaller than
the reference distance, the tx power is returned.

ThreeLogDistancePropagationLossModel
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

This model implements a log distance path loss propagation model with three distance
fields. This model is the same as ns3::LogDistancePropagationLossModel
except that it has three distance fields: near, middle and far with
different exponents.

Within each field the reception power is calculated using the log-distance
propagation equation:

.. math::

  L = L_0 + 10 \cdot n_0 \log_{10}(\frac{d}{d_0})

Each field begins where the previous ends and all together form a continuous function.

There are three valid distance fields: near, middle, far. Actually four: the
first from 0 to the reference distance is invalid and returns txPowerDbm.

.. math::

  \underbrace{0 \cdots\cdots}_{=0} \underbrace{d_0 \cdots\cdots}_{n_0} \underbrace{d_1 \cdots\cdots}_{n_1} \underbrace{d_2 \cdots\cdots}_{n_2} \infty

Complete formula for the path loss in dB:


.. math::

  \displaystyle L =
  \begin{cases}
  0 & d < d_0 \\
  L_0 + 10 \cdot n_0 \log_{10}(\frac{d}{d_0}) & d_0 \leq d < d_1 \\
  L_0 + 10 \cdot n_0 \log_{10}(\frac{d_1}{d_0}) + 10 \cdot n_1 \log_{10}(\frac{d}{d_1}) & d_1 \leq d < d_2 \\
  L_0 + 10 \cdot n_0 \log_{10}(\frac{d_1}{d_0}) + 10 \cdot n_1 \log_{10}(\frac{d_2}{d_1}) + 10 \cdot n_2 \log_{10}(\frac{d}{d_2})& d_2 \leq d
  \end{cases}

where:


  :math:`d_0, d_1, d_2` : three distance fields (m)

  :math:`n_0, n_1, n_2` : path loss distance exponent for each field (unitless)

  :math:`L_0` : path loss at reference distance (dB)

  :math:`d` :  - distance (m)

  :math:`L` : path loss (dB)

When the path loss is requested at a distance smaller than the reference
distance :math:`d_0`, the tx power (with no path loss) is returned. The
reference distance defaults to 1m and reference loss defaults to
:cpp:class:`FriisPropagationLossModel` with 5.15 GHz and is thus :math:`L_0` = 46.67 dB.

RangePropagationLossModel
~~~~~~~~~~~~~~~~~~~~~~~~~

This propagation loss depends only on the distance (range) between transmitter and receiver.

The single MaxRange attribute (units of meters) determines path loss.
Receivers at or within MaxRange meters receive the transmission at the
transmit power level. Receivers beyond MaxRange receive at power
-1000 dBm (effectively zero).

NakagamiPropagationLossModel
~~~~~~~~~~~~~~~~~~~~~~~~~~~~

This propagation loss model implements the Nakagami-m fast fading
model, which accounts for the variations in signal strength due to multipath
fading. The model does not account for the path loss due to the
distance traveled by the signal, hence for typical simulation usage it
is recommended to consider using it in combination with other models
that take into account this aspect.

The Nakagami-m distribution is applied to the power level. The probability density function is defined as

.. math::

  p(x; m, \omega) = \frac{2 m^m}{\Gamma(m) \omega^m} x^{2m - 1} e^{-\frac{m}{\omega} x^2} )

with :math:`m` the fading depth parameter and :math:`\omega` the average received power.

It is implemented by either a :cpp:class:`GammaRandomVariable` or a :cpp:class:`ErlangRandomVariable`
random variable.

The implementation of the model allows to specify different values of
the :math:`m` parameter (and hence different fast fading profiles)
for three different distance ranges:

.. math::

  \underbrace{0 \cdots\cdots}_{m_0} \underbrace{d_1 \cdots\cdots}_{m_1} \underbrace{d_2 \cdots\cdots}_{m_2} \infty

For :math:`m = 1` the Nakagami-m distribution equals the Rayleigh distribution. Thus
this model also implements Rayleigh distribution based fast fading.

JakesPropagationLossModel
~~~~~~~~~~~~~~~~~~~~~~~~~

This model implements a single path stationary Jakes propagation loss model for simulating Rayleigh fading channels.
This model was first described in Microwave Mobile Communications [2]_, but the implementation available in ns-3 is based on a later document by Zheng et al. [3]_ (Section II.A).
The Jakes method is used to model effective Rayleigh fading channels through a deterministic approach, providing a
computational simplification at the cost of slightly decreased accuracy compared to statistical methods.
This model considers one transmitter-receiver pair and calculates the complex channel coefficients that represent the fading envelope.

The model generates complex channel coefficients using the sum-of-sinusoids approach:

.. math::

  X(t) = X_c(t) + j X_s(t)

where the in-phase and quadrature components are given by:

.. math::

  X_c(t) = \frac{2}{\sqrt{M}}\sum_{n=1}^{M}\cos(\psi_n)\cos(\omega_d t\cos(\alpha_n)+\phi_n)

.. math::

  X_s(t) = \frac{2}{\sqrt{M}}\sum_{n=1}^{M}\sin(\psi_n)\cos(\omega_d t\cos(\alpha_n)+\phi_n)

with the angle of arrival for the n-th sinusoid:

.. math::

  \alpha_n = \frac{2\pi n - \pi + \theta}{4M}, \quad n=1,2, \ldots,M

where:

  :math:`M` : number of sinusoids (determines accuracy vs. computational complexity)
  :math:`\omega_d` : maximum Doppler frequency (rad/s)
  :math:`\theta` : uniformly distributed random variable over :math:[-\pi, \pi)
  :math:`\phi_n` : uniformly distributed random phase over :math:[-\pi, \pi) for each sinusoid
  :math:`\psi_n` : uniformly distributed random variable over :math:[-\pi, \pi) for each sinusoid
  :math:`t` : time variable

The parameters :math:\theta, :math:\phi_n, and :math:\psi_n are statistically independent and uniformly distributed over :math:[-\pi, \pi) for all :math:n. The resulting complex coefficient :math:X(t) has a magnitude that follows a Rayleigh distribution, making it suitable for modeling non-line-of-sight propagation scenarios.

The channel gain in dB is calculated from the complex coefficient as:

.. math::

  G_{dB}(t) = 10 \log_{10}\left(\frac{\left|X(t)\right|^2}{2}\right)

where :math:\left|X(t)\right|^2 = X_c(t)^2 + X_s(t)^2 is the squared magnitude of the complex coefficient.
The implementation uses oscillators where each oscillator contributes:

.. math::

  \text{oscillator}_n(t) = A_n e^{j(\omega_n t + \phi)}

with complex amplitude:

.. math::

  A_n = \frac{2}{\sqrt{M}} e^{j\psi_n} = \frac{2}{\sqrt{M}}(\cos(\psi_n) + j\sin(\psi_n))

and angular frequency:

.. math::

  \omega_n = \omega_d \cos(\alpha_n)

The total complex gain is the sum of all oscillator contributions.

FixedRssLossModel
~~~~~~~~~~~~~~~~~

This model sets a constant received power level independent of the transmit power.

The received power is constant independent of the transmit power; the user
must set received power level.  Note that if this loss model is chained to other loss
models, it should be the first loss model in the chain.
Else it will disregard the losses computed by loss models that precede it in the chain.

RandomPropagationLossModel
~~~~~~~~~~~~~~~~~~~~~~~~~~

This model implements a completely random propagation loss mechanism where the attenuation varies
randomly for each transmission, regardless of the distance or environmental conditions between nodes.
The propagation loss changes every time the model is called, meaning that all packets (even those
transmitted between two fixed nodes) experience independent random propagation losses.

*Purpose and Use Cases*:

The Random Propagation Loss Model is primarily designed for software testing purposes
rather than for modeling a real-world channel. It serves several specific use cases:

* Show how to randomize results and work with the random stream module

* Fuzzing Testing: Provides random inputs to test the robustness of networking protocols and applications under unpredictable channel conditions

* Development Testing: Helps developers identify edge cases and validate that their code handles a wide range of signal strength variations

* Statistical Analysis: Enables Monte Carlo simulations where propagation effects need to be decoupled from spatial relationships

This model could also be used to generate something akin to small scale
fading effects when paired with a path loss model, if the user wanted to
create some new model from scratch using a specially-designed random
variable.


*Mathematical Formulation*:

The received power is calculated as:

.. math::

  P_r = P_t - X

where:

  :math:`P_r` : received power in dBm
  :math:`P_t` : transmitted power in dBm
  :math:`X` : random attenuation value in dB, drawn from the configured random variable

The attenuation value :math:X is generated independently for each call to the model, ensuring complete randomness across all transmissions.
Configuration:
The model uses a configurable random variable to determine the attenuation values:


Default: ns3::ConstantRandomVariable[Constant=1.0] (constant 1 dB attenuation)

Configurable: Any random variable stream can be used (uniform, exponential, normal, etc.)

Example Configurations:

.. sourcecode:: cpp

  // Uniform random attenuation between 0 and 10 dB
  randomLoss->SetAttribute("Variable", StringValue("ns3::UniformRandomVariable[Min=0.0|Max=10.0]"));

  // Normal distribution with mean 5 dB, standard deviation 2 dB
  randomLoss->SetAttribute("Variable", StringValue("ns3::NormalRandomVariable[Mean=5.0|Variance=4.0]"));

  // Exponential distribution with mean 3 dB
  randomLoss->SetAttribute("Variable", StringValue("ns3::ExponentialRandomVariable[Mean=3.0]"));

Important Characteristics:

* No Spatial Correlation: The loss is completely independent of distance between transmitter and receiver

* No Environmental Modeling: Physical obstacles, terrain, or atmospheric conditions are ignored

* Temporal Independence: Each packet transmission experiences an independent random loss

* Deterministic Reproducibility: When using the same random seed, results are reproducible for testing

Stream Management:

The model supports proper random stream assignment for reproducible results across simulation runs. The random variable stream can be configured to ensure deterministic behavior when needed for regression testing.

MatrixPropagationLossModel
~~~~~~~~~~~~~~~~~~~~~~~~~~

The propagation loss is fixed for each pair of nodes and doesn't depend on their actual positions.
This model should be useful for synthetic tests. Note that by default the propagation loss is
assumed to be symmetric.

Cost231PropagationLossModel
~~~~~~~~~~~~~~~~~~~~~~~~~~~

This model implements the COST 231 [5]_ propagation loss model, also known as the Hata Model PCS Extension.
It is a radio propagation model that extends the Hata Model (which in turn is based on the Okumura Model)
to cover a more elaborate range of frequencies.

COST (COopération européenne dans le domaine de la recherche Scientifique et Technique) is a European Union
Forum for cooperative scientific research which developed this model based on various experiments and research
studies. This model is specifically applicable to urban areas and can be extended to evaluate path loss in
suburban or rural quasi-open/open areas.

*Model Applicability*:

* Frequency Range: 1500 MHz to 2000 MHz
* Mobile Station Antenna Height: 1 to 10 meters
* Base Station Antenna Height: 30 to 200 meters
* Link Distance: up to 20 kilometers
* Environment: Urban areas (primary), extensible to suburban/rural

*Mathematical Formulation*:

The path loss in dB is calculated using the COST 231 formula:

.. math::

  L = 46.3 + 33.9 \log_{10}(f) - 13.82 \log_{10}(h_b) - C_H + (44.9 - 6.55 \log_{10}(h_b)) \log_{10}(d) + S

where the mobile antenna height correction factor :math:`C_H` is given by:

.. math::
  C_H = 0.8 + (1.11 \log_{10}(f) - 0.7) h_m - 1.56 \log_{10}(f)

*Parameters*:

  :math:`f` : frequency in MHz
  :math:`h_b` : base station antenna height in meters
  :math:`h_m` : mobile station antenna height in meters
  :math:`d` : distance between transmitter and receiver in kilometers
  :math:`S` : shadowing factor in dB (default: 10 dB)
  :math:`L` : path loss in dB

Model Behavior:

For distances smaller than the minimum distance threshold (default 0.5m), the model returns 0 dB path loss
The model includes a configurable shadowing factor to account for environmental variations
Default parameters are set for 2.3 GHz frequency with base station height of 50m and mobile station height of 3m

Implementation Notes:

The model uses logarithmic calculations in base 10, with frequency converted to MHz, distance to kilometers, and all height measurements in meters. The final result represents the path loss that should be subtracted from the transmitted power to obtain the received power level.

OkumuraHataPropagationLossModel
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

This model is used to model open area pathloss for long distance (i.e., > 1 Km).
In order to include all the possible frequencies usable by LTE we need to consider
several variants of the well known Okumura Hata model. In fact, the original Okumura
Hata model [4]_ is designed for frequencies ranging from 150 MHz to 1500 MHz,
the COST231 [5]_ extends it for the frequency range from 1500 MHz to 2000 MHz.
Another important aspect is the scenarios considered by the models, in fact the all
models are originally designed for urban scenario and then only the standard one and
the COST231 are extended to suburban, while only the standard one has been extended
to open areas. Therefore, the model cannot cover all scenarios at all frequencies.
In the following we detail the models adopted.

The pathloss expression of the COST231 OH is:

.. math::

  L = 46.3 + 33.9\log{f} - 13.82 \log{h_\mathrm{b}} + (44.9 - 6.55\log{h_\mathrm{b}})\log{d} - F(h_\mathrm{M}) + C

where

.. math::

  F(h_\mathrm{M}) = \left\{\begin{array}{ll} (1.1\log(f))-0.7 \times h_\mathrm{M} - (1.56\times \log(f)-0.8) & \mbox{for medium and small size cities} \\ 3.2\times (\log{(11.75\times h_\mathrm{M}}))^2 & \mbox{for large cities}\end{array} \right.

.. math::

  C = \left\{\begin{array}{ll} 0dB & \mbox{for medium-size cities and suburban areas} \\ 3dB & \mbox{for large cities}\end{array} \right.

and

  :math:`f` : frequency [MHz]

  :math:`h_\mathrm{b}` : eNB height above the ground [m]

  :math:`h_\mathrm{M}` : UE height above the ground [m]

  :math:`d` : distance [km]

  :math:`log` : is a logarithm in base 10 (this for the whole document)


This model is only for urban scenarios.

The pathloss expression of the standard OH in urban area is:

.. math::

  L = 69.55 + 26.16\log{f} - 13.82 \log{h_\mathrm{b}} + (44.9 - 6.55\log{h_\mathrm{b}})\log{d} - C_\mathrm{H}

where for small or medium sized city

.. math::

  C_\mathrm{H} = 0.8 + (1.1\log{f} - 0.7)h_\mathrm{M} -1.56\log{f}

and for large cities

.. math::

  C_\mathrm{H} = \left\{\begin{array}{ll} 8.29 (\log{(1.54h_M)})^2 -1.1 & \mbox{if } 150\leq f\leq 200 \\ 3.2(\log{(11.75h_M)})^2 -4.97 & \mbox{if } 200<f\leq 1500\end{array} \right.

There extension for the standard OH in suburban is

.. math::

  L_\mathrm{SU} = L_\mathrm{U} - 2 \left(\log{\frac{f}{28}}\right)^2 - 5.4

where

  :math:`L_\mathrm{U}` : pathloss in urban areas

The extension for the standard OH in open area is

.. math::

  L_\mathrm{O} = L_\mathrm{U} - 4.78 (\log{f})^2 + 18.33\log{f} - 40.94


The literature lacks of extensions of the COST231 to open area (for suburban it seems that
we can just impose C = 0); therefore we consider it a special case of the suburban one.

Kun2600MhzPropagationLossModel
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

This is the empirical model for the pathloss at 2600 MHz for urban areas which is described in Kun et al. [8]_.
The model is as follows. Let :math:`d` be the distance between the transmitter and the receiver
in meters; the pathloss :math:`L` in dB is calculated as:

.. math::

  L = 36 + 26\log{d}

ItuR1411LosPropagationLossModel
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

This model is designed for Line-of-Sight (LoS) short range outdoor communication in the
frequency range 300 MHz to 100 GHz.  This model provides an upper and lower bound
respectively according to the following formulas

.. math::

  L_\mathrm{LoS,l} = L_\mathrm{bp} + \left\{\begin{array}{ll} 20\log{\frac{d}{R_\mathrm{bp}}} & \mbox{for $d \le R_\mathrm{bp}$} \\ 40\log{\frac{d}{R_\mathrm{bp}}} & \mbox{for $d > R_\mathrm{bp}$}\end{array} \right.

.. math::

  L_\mathrm{LoS,u} = L_\mathrm{bp} + 20 + \left\{\begin{array}{ll} 25\log{\frac{d}{R_\mathrm{bp}}} & \mbox{for $d \le R_\mathrm{bp}$} \\ 40\log{\frac{d}{R_\mathrm{bp}}} & \mbox{for $d > R_\mathrm{bp}$}\end{array} \right.

where the breakpoint distance is given by

.. math::

  R_\mathrm{bp} \approx \frac{4h_\mathrm{b}h_\mathrm{m}}{\lambda}

and the above parameters are

  :math:`\lambda` : wavelength [m]

  :math:`h_\mathrm{b}` : eNB height above the ground [m]

  :math:`h_\mathrm{m}` : UE height above the ground [m]

  :math:`d` : distance [m]

and :math:`L_{bp}` is the value for the basic transmission loss at the break point, defined as:

.. math::

  L_{bp} = \left|20\log \left(\frac{\lambda^2}{8\pi h_\mathrm{b}h\mathrm{m}}\right)\right|

The value used by the simulator is the average one for modeling the median pathloss.


ItuR1411NlosOverRooftopPropagationLossModel
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

This model is designed for Non-Line-of-Sight (LoS) short range outdoor communication over
rooftops in the frequency range 300 MHz to 100 GHz. This model includes several scenario-dependent
parameters, such as average street width, orientation, etc. It is advised to set the values of
these parameters manually (using the ns-3 attribute system) according to the desired scenario.

In detail, the model is based on work by Walfisch et al. [6]_ and Ikegami et al. [7]_, where the loss is expressed
as the sum of free-space loss (:math:`L_{bf}`), the diffraction loss from rooftop to
street (:math:`L_{rts}`) and the reduction due to multiple screen diffraction past
rows of building (:math:`L_{msd}`). The formula is:

.. math::

  L_{NLOS1} = \left\{ \begin{array}{ll} L_{bf} + L_{rts} + L_{msd} & \mbox{for } L_{rts} + L_{msd} > 0 \\ L_{bf} & \mbox{for } L_{rts} + L_{msd} \le 0\end{array}\right.

The free-space loss is given by:

.. math::

  L_{bf} = 32.4 + 20 \log {(d/1000)} + 20\log{(f)}

where:

  :math:`f` : frequency [MHz]

  :math:`d` : distance (where :math:`d > 1`) [m]

The term :math:`L_{rts}` takes into account the width of the street and its orientation, according to the formulas

.. math::

  L_{rts} = -8.2 - 10\log {(w)} + 10\log{(f)} + 20\log{(\Delta h_m)} + L_{ori}

  L_{ori} = \left\{ \begin{array}{lll} -10 + 0.354\varphi & \mbox{for } 0^{\circ} \le \varphi < 35^{\circ} \\ 2.5 + 0.075(\varphi-35) & \mbox{for } 35^{\circ} \le \varphi < 55^{\circ} \\ 4.0 -0.114(\varphi-55) & \mbox{for } 55^{\circ} \varphi \le 90^{\circ}\end{array}\right.

  \Delta h_m = h_r - h_m

where:

  :math:`h_r` : is the height of the rooftop [m]

  :math:`h_m` : is the height of the mobile [m]

  :math:`\varphi` : is the street orientation with respect to the direct path (degrees)


The multiple screen diffraction loss depends on the BS antenna height relative to the building
height and on the incidence angle. The former is selected as the higher antenna in the communication
link. Regarding the latter, the "settled field distance" is used for select the proper model;
its value is given by

.. math::

  d_{s} = \frac{\lambda d^2}{\Delta h_{b}^2}

with

  :math:`\Delta h_b = h_b - h_m`

Therefore, in case of :math:`l > d_s` (where `l` is the distance over which the building extend),
it can be evaluated according to

.. math::

  L_{msd} = L_{bsh} + k_{a} + k_{d}\log{(d/1000)} + k_{f}\log{(f)} - 9\log{(b)}

  L_{bsh} = \left\{ \begin{array}{ll} -18\log{(1+\Delta h_{b})} & \mbox{for } h_{b} > h_{r} \\ 0 & \mbox{for } h_{b} \le h_{hr} \end{array}\right.

  k_a = \left\{ \begin{array}{lll}
      71.4 & \mbox{for } h_{b} > h_{r} \mbox{ and } f>2000 \mbox{ MHz} \\
      54 & \mbox{for } h_{b} > h_{r} \mbox{ and } f\le2000 \mbox{ MHz} \\
      54-0.8\Delta h_b & \mbox{for } h_{b} \le h_{r} \mbox{ and } d \ge 500 \mbox{ m} \\
      54-1.6\Delta h_b & \mbox{for } h_{b} \le h_{r} \mbox{ and } d < 500 \mbox{ m} \\
      \end{array} \right.

  k_d = \left\{ \begin{array}{ll}
        18 & \mbox{for } h_{b} > h_{r} \\
        18 -15\frac{\Delta h_b}{h_r} & \mbox{for } h_{b} \le h_{r}
        \end{array} \right.

  k_f = \left\{ \begin{array}{ll}
        -8 & \mbox{for } f>2000 \mbox{ MHz} \\
        -4 + 0.7(f/925 -1) & \mbox{for medium city and suburban centres and} f\le2000 \mbox{ MHz} \\
        -4 + 1.5(f/925 -1) & \mbox{for metropolitan centres and } f\le2000 \mbox{ MHz}
        \end{array}\right.


Alternatively, in case of :math:`l < d_s`, the formula is:

.. math::

  L_{msd} = -10\log{\left(Q_M^2\right)}

where

.. math::

  Q_M = \left\{ \begin{array}{lll}
        2.35\left(\frac{\Delta h_b}{d}\sqrt{\frac{b}{\lambda}}\right)^{0.9} & \mbox{for } h_{b} > h_{r} \\
        \frac{b}{d} &  \mbox{for } h_{b} \approx h_{r} \\
        \frac{b}{2\pi d}\sqrt{\frac{\lambda}{\rho}}\left(\frac{1}{\theta}-\frac{1}{2\pi + \theta}\right) & \mbox{for }  h_{b} < h_{r}
        \end{array}\right.


where:

.. math::

  \theta = arc tan \left(\frac{\Delta h_b}{b}\right)

  \rho = \sqrt{\Delta h_b^2 + b^2}

ThreeGppPropagationLossModel
~~~~~~~~~~~~~~~~~~~~~~~~~~~~

The base class :cpp:class:`ThreeGppPropagationLossModel` and its derived classes implement
the path loss and shadow fading models described in 3GPP TR 38.901 [9]_.
3GPP TR 38.901 includes multiple scenarios modeling different propagation
environments, i.e., indoor, outdoor urban and rural, for frequencies between
0.5 and 100 GHz.

*Implemented features:*

  * Path loss and shadowing models (3GPP TR 38.901, Sec. 7.4.1)
  * Autocorrelation of shadow fading (3GPP TR 38.901, Sec. 7.4.4)
  * `Channel condition models <propagation.html#threegppchannelconditionmodel>`_ (3GPP TR 38.901, Sec. 7.4.2)
  * O2I Low/High Building penetration losses (3GPP TR 38.901, Sec. 7.4.3.1).
    The Low/High Building penetration losses can be enabled for UEs that are in
    O2I channel condition state. Below 6 GHz, the UMa and UMi-Street Canyon O2I
    links use instead the model of Table 7.4.3-3, while the RMa ones keep the
    low-loss model, the only one applicable to RMa.
    For determining the O2O/O2I state in ns-3 there are two possible scenario setups:
    1) ns-3 buildings and :cpp:class:`BuildingsChannelConditionModel` are used.
    Then the O2I condition is calculated based on the buildings in the scenario.
    In this case losses are considered by default, however there is the option
    to disable them by setting the :cpp:class:`ThreeGppPropagationLossModel`
    attribute BuildingPenetrationLossesEnabled to false.
    2) ns-3 buildings are not used, instead one of the 3GPP stochastic channel condition
    models is used, such as: :cpp:class:`ThreeGppRmaChannelConditionModel`,
    :cpp:class:`ThreeGppUmaChannelConditionModel`, :cpp:class:`ThreeGppUmiStreetCanyonChannelConditionModel`.
    These models are extended to calculate the O2O/O2I state probabilistically.
    Additionally, it is possible to configure to calculate O2I condition
    deterministically based on the UE height. In both cases, the O2O/O2I is updated
    at the same time as LOS/nLOS, i.e. with the same periodicity.
    For other 3GPP channel condition models in ns-3 there are no O2I losses because
    both TX and RX, are either indoor or outdoor, such as in the case of indoor or
    V2V scenarios.
    For this case, to consider O2I Low/High Losses, the attribute of the
    :cpp:class:`ChannelCondition` O2iThreshold (that indicates the ratio between
    O2O and O2I states) must be set to a value different from 0. Possible values
    are from 0 to 1, with 1 corresponding to 100% O2I conditions.
  * O2I Car penetration losses (3GPP TR 38.901, Sec. 7.4.3.2), added for every
    node moving between 30 and 120 km/h. The V2V models do not add them, as the
    antennas are mounted on the vehicles.

**Configuration**

The :cpp:class:`ThreeGppPropagationLossModel` instance is paired with a :cpp:class:`ChannelConditionModel`
instance used to retrieve the LOS/NLOS channel condition. By default, a 3GPP
channel condition model related to the same scenario is set (e.g., by default,
:cpp:class:`ThreeGppRmaPropagationLossModel` is paired with
:cpp:class:`ThreeGppRmaChannelConditionModel`), but it can be configured using
the method SetChannelConditionModel. The channel condition models are stored inside the
``propagation`` module, for a limitation of the current spectrum API and to avoid
a circular dependency between the spectrum and the ``propagation`` modules. Please
note that it is necessary to install at least one :cpp:class:`ChannelConditionModel` when
using any :cpp:class:`ThreeGppPropagationLossModel` subclass. Please look below for more
information about the Channel Condition models.

The operating frequency has to be set using the attribute "Frequency",
otherwise an assert is raised. The addition of the shadow fading component can
be enabled/disabled through the attribute "ShadowingEnabled".
Other scenario-related parameters can be configured through attributes of the
derived classes.

One other attribute, "EnforceParameterRanges", can be set to true if the
model is configured with parameters that fall outside of the applicability
range specified in TR38.901.  By default, the simulator will only warn
(if logging is enabled) if a value is outside of the applicability range.
If this parameter is set to true, the simulation will abort with an
error message (instead of just logging a warning) if the applicability range
is exceeded.

**Implementation details**

The method DoCalcRxPower computes the propagation loss considering the path loss
and the shadow fading (if enabled). The path loss is computed by the method
GetLossLos or GetLossNlos depending on the LOS/NLOS channel condition, and their
implementation is left to the derived classes. The shadow fading is computed by
the method GetShadowing, which generates an additional random loss component
characterized by Gaussian distribution with zero mean and scenario-specific
standard deviation: the one of TR 38.901 Table 7.4.1-1 for the LOS and NLOS
states, and the one of the O2I column of Table 7.5-6 for O2I links (method
GetO2iShadowingStd), which below 6 GHz is also the value of Table 7.4.3-3.
Subsequent shadowing components of each BS-UT link are
correlated as described in 3GPP TR 38.901, Sec. 7.4.4 [9]_.

The BS of a link, whose height is an input of the path loss, is the endpoint with
a net device of one of the types of the "SiteNetDeviceTypes" attribute of the
channel condition model (by default the LTE eNB and NR gNB devices, and their
child types), and the other endpoint is the UT. The links between two BSs
(backhaul) or two UTs (sidelink) require other 3GPP channel models, which are not
supported: these links, and the ones of nodes without net devices, take the higher
endpoint as the BS.

When the attribute "InterUeSpatialConsistency" of the channel condition model
is enabled (see :ref:`sec-inter-ue-spatial-consistency`), the shadow fading is
instead a sample of a per-site ``SpatialGaussianField`` at the terminal
position (drop-based spatial consistency of 3GPP TR 38.901, Sec. 7.6.3.1):
links from the same site to nearby terminals obtain correlated shadowing, and
the draw is repeatable across model instances. Table 7.5-6 specifies a
shadow-fading correlation distance for each of the LOS, NLOS and O2I link
states; each state samples its own, independent field with the corresponding
distance, so an indoor terminal (O2I) uses the O2I column whatever its LOS/NLOS
state. The indoor distance and the penetration loss deviation of the O2I
building penetration loss are likewise spatially consistent (Sec. 7.6.3.3):
the indoor distance is the minimum of two spatially consistent uniform
variables with a 25 m correlation distance (a single one below 6 GHz), and the
deviation is a spatially consistent normal variable with a 10 m correlation
distance. Being properties of the terminal location, they do not depend on
the site.

*Note 1*: The TR defines height ranges for UTs and BSs, depending on the chosen
propagation model (for the exact values, please see below in the specific model
documentation). If the user does not set correct values, the model will emit
a warning but perform the calculation anyway.

*Note 2*: The 3GPP model is originally intended to be used to represent BS-UT
links. However, in ns-3, we may need to compute the pathloss between two BSs
or UTs to evaluate the interference. We have decided to support this case by
considering the tallest node as a BS and the smallest as a UT. As a consequence,
the height values may be outside the validity range of the chosen class:
therefore, an inaccuracy warning may be printed, but it can be ignored.

There are four derived class, each one implementing the propagation model for a different scenario:

ThreeGppRMaPropagationLossModel
```````````````````````````````

This class implements the LOS/NLOS path loss and shadow fading models described in 3GPP TR 38.901 [9]_, Table 7.4.1-1 for the RMa scenario.
It supports frequencies between 0.5 and 30 GHz.
It is possible to configure some scenario-related parameters through the attributes AvgBuildingHeight and AvgStreetWidth.

As specified in the TR, the 2D distance between the transmitter and the receiver
should be between 10 m and 10 km for the LOS case, or between 10 m and 5 km for
the NLOS case, otherwise the model may not be accurate (a warning message is
printed if the user has enabled logging on the model, or the simulation aborts, depending on whether "EnforceParameterRanges" is set to true). Also, the height of the
base station (hBS) should be between 10 m and 150 m, while the height of the
user terminal (hUT) should be between 1 m and 10 m.

ThreeGppUMaPropagationLossModel
```````````````````````````````

This implements the LOS/NLOS path loss and shadow fading models described in 3GPP
TR 38.901 [9]_, Table 7.4.1-1 for the UMa scenario. It supports frequencies
between 0.5 and 100 GHz.

As specified in the TR, the 2D distance between the transmitter and the receiver
should be between 10 m and 5 km both for the LOS and NLOS cases, otherwise the model may not be
accurate (a warning message is printed if the user has enabled logging on the model, or the simulation aborts, depending on whether "EnforceParameterRanges" is set to true).
Also, the height of the base station (hBS) should be 25 m and the height of the
user terminal (hUT) should be between 1.5 m and 22.5 m.

ThreeGppUmiStreetCanyonPropagationLossModel
```````````````````````````````````````````

This implements the LOS/NLOS path loss and shadow fading models described in 3GPP
TR 38.901 [9]_, Table 7.4.1-1 for the UMi-Street Canyon scenario. It
supports frequencies between 0.5 and 100 GHz.

As specified in the TR, the 2D distance between the transmitter and the receiver
should be between 10 m and 5 km both for the LOS and NLOS cases, otherwise the model may not be
accurate (a warning message is printed if the user has enabled logging on
the model, or the simulation aborts, depending on whether "EnforceParameterRanges" is set to true). Also, the height of the base station (hBS) should be 10 m and the
height of the user terminal (hUT) should be between 1.5 m and 10 m (the validity
range is reduced because we assume that the height of the UT nodes is always
lower that the height of the BS nodes).

ThreeGppIndoorOfficePropagationLossModel
````````````````````````````````````````

This implements the LOS/NLOS path loss and shadow fading models described in 3GPP
TR 38.901 [9]_, Table 7.4.1-1 for the Indoor-Office scenario. It supports
frequencies between 0.5 and 100 GHz.

As specified in the TR, the 3D distance between the transmitter and the receiver
should be between 1 m and 150 m both for the LOS and NLOS cases, otherwise the
model may not be accurate (a warning log message is printed if the user has
enabled logging on the model, or the simulation aborts, depending on whether "EnforceParameterRanges" is set to true).

Testing
```````

The test suite :cpp:class:`ThreeGppPropagationLossModelsTestSuite` provides test cases for the classes
implementing the 3GPP propagation loss models.
The test cases :cpp:class:`ThreeGppRmaPropagationLossModelTestCase`,
:cpp:class:`ThreeGppUmaPropagationLossModelTestCase`,
:cpp:class:`ThreeGppUmiPropagationLossModelTestCase` and
:cpp:class:`ThreeGppIndoorOfficePropagationLossModelTestCase` compute the path loss between two nodes and compares it with the value obtained using the formulas in 3GPP TR 38.901 [9]_, Table 7.4.1-1.
The test case :cpp:class:`ThreeGppShadowingTestCase` checks if the shadowing is correctly computed by testing the deviation of the overall propagation loss from the path loss. The test is carried out for all the scenarios, both in LOS and NLOS condition.

ThreeGppNTNPropagationLossModel
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

Four different classes have been derived from the base class :cpp:class:`ThreeGppPropagationLossModel`
to support Non-Terrestrial Networks, one for each scenario presented in 3GPP TR 38.811 [12]_, i.e.,
dense urban, urban, suburban and rural.

*Implemented features:*

  * Line of Sight and Not Line of Sight (LOS/NLOS) probability models (3GPP TR 38.811, Sec. 6.6.1)
  * Path loss, shadowing models and clutter loss (3GPP TR 38.811, Sec. 6.6.2)
  * Atmospheric absorption model (3GPP TR 38.811, Sec. 6.6.4)
  * Ionospheric and tropospheric scintillation (3GPP TR 38.811, Sec. 6.6.6). The
    ionospheric one applies below 6 GHz to the links whose ground terminal is at a
    latitude of at most 20 degrees, north or south.
  * All the features already implemented in `ThreeGppPropagationLossModel <index.html#threegpppropagationlossmodel>`_


ThreeGppNTNDenseUrbanPropagationLossModel
`````````````````````````````````````````
This class implements the LOS/NLOS path loss and shadow fading models described in 3GPP
TR 38.811 [12]_, Table 6.6.2-1 for the Dense Urban scenario. It
supports frequencies between 0.5 and 100 GHz.

ThreeGppNTNUrbanPropagationLossModel
````````````````````````````````````
This class implements the LOS/NLOS path loss and shadow fading models described in 3GPP
TR 38.811 [12]_, Table 6.6.2-2 for the Urban scenario. It
supports frequencies between 0.5 and 100 GHz.

ThreeGppNTNSuburbanPropagationLossModel
```````````````````````````````````````
This class implements the LOS/NLOS path loss and shadow fading models described in 3GPP
TR 38.811 [12]_, Table 6.6.2-3 for the Suburban scenario. It
supports frequencies between 0.5 and 100 GHz.

ThreeGppNTNRuralPropagationLossModel
````````````````````````````````````
This class implements the LOS/NLOS path loss and shadow fading models described in 3GPP
TR 38.811 [12]_, Table 6.6.2-3 for the Rural scenario. It
supports frequencies between 0.5 and 100 GHz.


Usage
-----

This section describes how to effectively use propagation models in ns-3 simulations, covering basic configuration, advanced techniques, performance optimization, and common applications.

Basic Configuration
~~~~~~~~~~~~~~~~~~~

**Setting Up a Propagation Model**

The most fundamental step in using propagation models is configuring them properly in your ns-3 simulation. Here's the basic workflow:

1. Include Required Headers

.. sourcecode:: cpp

   #include "ns3/propagation-loss-model.h"
   #include "ns3/propagation-delay-model.h"
   #include "ns3/yans-wifi-helper.h"

2. Create and Configure the Channel

.. sourcecode:: cpp

   // Create the wireless channel
   YansWifiChannelHelper channel = YansWifiChannelHelper::Default();

   // Set the propagation loss model
   channel.AddPropagationLoss("ns3::FriisPropagationLossModel");

   // Set the propagation delay model
   channel.SetPropagationDelay("ns3::ConstantSpeedPropagationDelayModel");

3. Apply to PHY Helper

.. sourcecode:: cpp

   YansWifiPhyHelper phy;
   phy.SetChannel(channel.Create());

**Setting Model Parameters**

Most propagation models accept parameters that can be configured using attributes:

.. sourcecode:: cpp

   // Configure Friis model parameters
   channel.AddPropagationLoss("ns3::FriisPropagationLossModel",
                              "Frequency", DoubleValue(2.4e9),
                              "SystemLoss", DoubleValue(1.0));

.. sourcecode:: cpp

   // Configure Log Distance model
   channel.AddPropagationLoss("ns3::LogDistancePropagationLossModel",
                              "Exponent", DoubleValue(3.0),
                              "ReferenceDistance", DoubleValue(1.0),
                              "ReferenceLoss", DoubleValue(46.6777));

**Using Different Models**

ns-3 provides several built-in propagation models:

.. sourcecode:: cpp

   // Free space model (ideal conditions)
   channel.AddPropagationLoss("ns3::FriisPropagationLossModel");

.. sourcecode:: cpp

   // Log distance model (general purpose)
   channel.AddPropagationLoss("ns3::LogDistancePropagationLossModel");

.. sourcecode:: cpp

   // Two-ray ground reflection model
   channel.AddPropagationLoss("ns3::TwoRayGroundPropagationLossModel");

.. sourcecode:: cpp

   // Okumura-Hata model (urban environments)
   channel.AddPropagationLoss("ns3::OkumuraHataPropagationLossModel");

Model Stacking
~~~~~~~~~~~~~~

One must be aware of the stackability of propagation models in ns-3. This allows you to combine different propagation effects for more realistic simulations but if not used properly, it may lead to flawed results. The order matters! The Base model should be set first, then additional effects

Propagation loss models can be chained together, where each model in the chain applies its loss calculation to the signal:

.. sourcecode:: cpp

   YansWifiChannelHelper channel = YansWifiChannelHelper::Default();
   // Free space model (ideal conditions)
   channel.AddPropagationLoss("ns3::FriisPropagationLossModel");
   // Add a random propagation loss model for fading
   channel.AddPropagationLoss("ns3::RandomPropagationLossModel");

As the above example shows, the stacking of models is very easy and does not require any additional tool. This also means that the user must be careful not to stack models by inadvertence.

Classification for stacking
~~~~~~~~~~~~~~~~~~~~~~~~~~~

If we take the list of available loss models and create two categories, base loss model and stacking models, here is the result:

**Base Models (Primary Path Loss - Use ONE (1) as foundation)**:

   * FriisPropagationLossModel
   * TwoRayGroundPropagationLossModel
   * LogDistancePropagationLossModel
   * ThreeLogDistancePropagationLossModel
   * RangePropagationLossModel
   * OkumuraHataPropagationLossModel
   * Cost231PropagationLossModel
   * ItuR1411LosPropagationLossModel
   * ItuR1411NlosOverRooftopPropagationLossModel
   * Kun2600MhzPropagationLossModel

**Stacking Models (Additional Effects - Stack on base models)**:

   * JakesPropagationLossModel
   * RandomPropagationLossModel
   * NakagamiPropagationLossModel
   * FixedRssLossModel
   * MatrixPropagationLossModel

**Complete 3GPP Models (Self-contained)**:

3GPP models are comprehensive, do not stack other models with them as they already include multiple propagation effects.

   * ThreeGppPropagationLossModel

      * ThreeGppRMaPropagationLossModel
      * ThreeGppUMaPropagationLossModel
      * ThreeGppUmiStreetCanyonPropagationLossModel
      * ThreeGppIndoorOfficePropagationLossModel
      * ThreeGppNTNDenseUrbanPropagationLossModel
      * ThreeGppNTNUrbanPropagationLossModel
      * ThreeGppNTNSuburbanPropagationLossModel
      * ThreeGppNTNRuralPropagationLossModel

Typical Stacking Patterns
~~~~~~~~~~~~~~~~~~~~~~~~~

**Pattern 1: Base + Shadowing**

.. sourcecode:: cpp

   // Base path loss
   channel.AddPropagationLoss("ns3::LogDistancePropagationLossModel");
   // Add log-normal shadowing
   channel.AddPropagationLoss("ns3::RandomPropagationLossModel",
                           "Variable", StringValue("ns3::LogNormalRandomVariable[Mu=0.0|Sigma=4.0]"));

**Pattern 2: Base + Fading**

.. sourcecode:: cpp

   // Base path loss
   channel.AddPropagationLoss("ns3::FriisPropagationLossModel");
   // Add Nakagami fading
   channel.AddPropagationLoss("ns3::NakagamiPropagationLossModel");

**Pattern 3: Base + Shadowing + Fading**

.. sourcecode:: cpp

   // Base path loss
   channel.AddPropagationLoss("ns3::TwoRayGroundPropagationLossModel");
   // Add shadowing
   channel.AddPropagationLoss("ns3::RandomPropagationLossModel",
                           "Variable", StringValue("ns3::LogNormalRandomVariable[Mu=0.0|Sigma=6.0]"));
   // Add fading
   channel.AddPropagationLoss("ns3::JakesPropagationLossModel");

ChannelConditionModel
---------------------

The loss models require to know if two nodes are in Line-of-Sight (LoS) or if
they are not. The interface for that is represented by this class. The main
method is GetChannelCondition (a, b), which returns a :cpp:class:`ChannelCondition` object
containing the information about the channel state.

We modeled the LoS condition in two ways: (i) by using a probabilistic model
specified by the 3GPP (), and (ii) by using an ns-3 specific
building-aware model, which checks the space position of the BSs and the UTs.
For what regards the first option, the probability is independent of the node
location: in other words, following the 3GPP model, two UT spatially separated
by an epsilon may have different LoS conditions. To take into account mobility,
we have inserted a parameter called "UpdatePeriod," which indicates how often a
3GPP-based channel condition has to be updated. By default, this attribute is
set to 0, meaning that after the channel condition is generated, it is never
updated. With this default value, we encourage the users to run multiple
simulations with different seeds to get statistical significance from the data.
For the users interested in using mobile nodes, we suggest changing this
parameter to a value that takes into account the node speed and the desired
accuracy. For example, lower-speed node conditions may be updated in terms of
seconds, while high-speed UT or BS may be updated more often.

The two approach are coded, respectively, in the classes:

* :cpp:class:`ThreeGppChannelConditionModel`
* :cpp:class:`BuildingsChannelConditionModel` (see the ``building`` module documentation for further details)

ThreeGppChannelConditionModel
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~
This is the base class for the 3GPP channel condition models.
It provides the possibility to update the condition of each channel periodically,
after a given time period which can be configured through the attribute "UpdatePeriod".
If "UpdatePeriod" is set to 0, the channel condition is never updated.
It has five derived classes implementing the channel condition models described in 3GPP TR 38.901 [9]_ for different propagation scenarios.

The LOS probability of an O2I link of the RMa, UMa and UMi-Street Canyon scenarios
depends on the outdoor part of its 2D distance, :math:`d_{2D-out}` (3GPP TR
38.901 [9]_, Table 7.4.2-1). The indoor part, :math:`d_{2D-in}`, is drawn with the
O2I condition as specified in Sec. 7.4.3.1 and stored in the
:cpp:class:`ChannelCondition`, so that :cpp:class:`ThreeGppPropagationLossModel`
computes the building penetration loss with the same distance. Its distribution
below 6 GHz (Table 7.4.3-3) is selected by the
:cpp:class:`ThreeGppPropagationLossModel` configured with the channel condition
model. If several of them share a channel condition model, the last one to be
configured selects it.

When the attribute "InterUeSpatialConsistency" is enabled (see
:ref:`sec-inter-ue-spatial-consistency`), the uniform variate compared against
the LOS probability is obtained from a per-site ``SpatialGaussianField``
sampled at the terminal position (3GPP TR 38.901, Sec. 7.6.3.3, correlation
distance of Table 7.6.3.1-2): links from the same site to nearby terminals
obtain a consistent LOS/NLOS state, forming contiguous regions. The indoor
state (compared against the "O2iThreshold" attribute, with the 50 m
correlation distance of Table 7.6.3.1-2) and the building type (compared
against the "O2iLowLossThreshold" attribute, with a 50 m correlation distance)
are drawn the same way, from fields that do not depend on the site, so a
terminal obtains the same indoor state and building type towards every site.
When the O2I condition is derived from the terminal height
("LinkO2iConditionToAntennaHeight"), it is deterministic and thus already
spatially consistent.

ThreeGppRmaChannelConditionModel
````````````````````````````````
This class implements the statistical channel condition model described in 3GPP TR 38.901 [9]_, Table 7.4.2-1, for the RMa scenario.

ThreeGppUmaChannelConditionModel
````````````````````````````````
This class implements the statistical channel condition model described in 3GPP TR 38.901 [9]_, Table 7.4.2-1, for the UMa scenario.

ThreeGppUmiStreetCanyonChannelConditionModel
````````````````````````````````````````````
This class implements the statistical channel condition model described in 3GPP TR 38.901 [9]_, Table 7.4.2-1, for the UMi-Street Canyon scenario.

ThreeGppIndoorMixedOfficeChannelConditionModel
``````````````````````````````````````````````
This class implements the statistical channel condition model described in 3GPP TR 38.901 [9]_, Table 7.4.2-1, for the Indoor-Mixed office scenario.

ThreeGppIndoorOpenOfficeChannelConditionModel
`````````````````````````````````````````````
This class implements the statistical channel condition model described in 3GPP TR 38.901 [9]_, Table 7.4.2-1, for the Indoor-Open office scenario.

ThreeGppNTNChannelConditionModel
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~
This is the base class for the 3GPP NTN channel condition models.
It provides the possibility to update the condition of each channel periodically,
after a given time period which can be configured through the attribute "UpdatePeriod".
If "UpdatePeriod" is set to 0, the channel condition is never updated.
It has four derived classes implementing the channel condition models described in 3GPP TR 38.811 [12]_
for the different propagation scenarios. i.e., dense urban, urban, suburban and rural.

ThreeGppDenseUrbanChannelConditionModel
```````````````````````````````````````
This class implements the statistical channel condition model described in 3GPP TR 38.811 [12]_,
Table 6.6.1-1, for the Dense Urban scenario.

ThreeGppUrbanChannelConditionModel
``````````````````````````````````
This class implements the statistical channel condition model described in 3GPP TR 38.811 [12]_,
Table 6.6.1-1, for the Urban scenario.

ThreeGppSuburbanStreetCanyonChannelConditionModel
`````````````````````````````````````````````````
This class implements the statistical channel condition model described in 3GPP TR 38.811 [12]_,
Table 6.6.1-1, for the Suburban scenario.

ThreeGppRuralChannelConditionModel
``````````````````````````````````
This class implements the statistical channel condition model described in 3GPP TR 38.811 [12]_,
Table 6.6.1-1, for the Rural office scenario.


.. _sec-inter-ue-spatial-consistency:

Inter-UE spatial consistency
~~~~~~~~~~~~~~~~~~~~~~~~~~~~
The drop-based (inter-UE) spatial consistency of 3GPP TR 38.901 Sec. 7.6.3 is
enabled by the "InterUeSpatialConsistency" attribute of the
:cpp:class:`ChannelConditionModel` base class, which is the single switch of
the feature: the 3GPP channel condition models, the
:cpp:class:`ThreeGppPropagationLossModel` and the ``ThreeGppChannelModel`` of the
``spectrum`` module consult the channel condition model they are configured
with. Since the switch lives in the base class, the feature can also be used
with the deterministic channel condition models (e.g.,
:cpp:class:`AlwaysLosChannelConditionModel` or the
``BuildingsChannelConditionModel``), whose LOS/NLOS and O2I states are
consistent by construction.

The spatially consistent random variables are samples of
``SpatialGaussianField`` random fields owned by the site (base station)
endpoint of a link and evaluated at the position of the terminal endpoint.
Their autocorrelation is the exp(-d/dcor) of TR 38.901 in every horizontal
direction, within 0.006: as the exponential is a scale mixture of Gaussians,
each field is a weighted sum of five independent white-noise grids filtered
with Gaussian kernels of geometrically spread widths. A
site is a node holding a net device of one of the types listed in the
"SiteNetDeviceTypes" attribute, by default the LTE eNB and NR gNB devices. The
types are looked up by name, so the ``propagation`` module does not depend on
the modules defining them, and types whose module is not loaded are ignored.
Links with both or neither endpoints being sites (e.g., backhaul, sidelink, or
nodes without such devices) take the endpoint with the lower node id as the
site. Whether a node is a site is determined the first time it is queried and
cached, so the devices must be installed before the channel is evaluated.

The parameters of UTs on different floors are uncorrelated (TR 38.901 Sec. 7.5,
Step 4, and Table 7.6.3.4-2), so every field is also owned by a spatial region
of the terminal, given by the ``GetSpatialConsistencyRegion`` method of the
channel condition model: fields of different regions are independent, while
those of a region are correlated with the horizontal distance. By default, O2I
links are assigned the floor :math:`n_{fl} - 1` of the UT height model
:math:`h_{UT} = 3(n_{fl} - 1) + 1.5` m of TR 38.901 Table 7.2-1 (the ground
floor being region 0, as the outdoor links), and the other links region 0. The
``BuildingsChannelConditionModel`` uses the floor of the building the UT is in,
while the indoor office models, whose UTs share a floor, and the NTN models,
see above, use region 0 for all the UTs. As the regions only identify floors,
UTs on the same floor of nearby buildings remain correlated.

The fields are sampled at the horizontal (x, y) position of the terminal. NTN
nodes report ECEF positions (e.g., ``GeocentricEcefMobilityModel`` and
``LeoCircularOrbitMobilityModel``), whose x and y do not span the local ground
plane: distances in the field then differ from the ground distances, and
terminals far apart with close x and y coordinates may even share correlated
values. Spatially consistent NTN simulations would require sampling the fields
in a local tangent (east-north) plane of the terminals, which is not
implemented.

Testing
~~~~~~~
The test suite :cpp:class:`ChannelConditionModelsTestSuite` contains a single test case:

* :cpp:class:`ThreeGppChannelConditionModelTestCase`, which tests all the 3GPP channel condition models. It determines the channel condition between two nodes multiple times, estimates the LOS probability, and compares it with the value given by the formulas in 3GPP TR 38.901 [9]_, Table 7.4.2-1


PropagationDelayModel
---------------------

The following propagation delay models are implemented:

* ConstantSpeedPropagationDelayModel
* RandomPropagationDelayModel

ConstantSpeedPropagationDelayModel
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

In this model, the signal travels with constant speed based on the mobility models provided
as inputs to the `PropagationDelayModel::GetDelay()` method. The speed is set by the `Speed`
attribute, which defaults to the speed of light in a vacuum. The Euclidean distance between the
Tx and Rx antennas is used, and beware that, according to this model, the Earth is flat.

RandomPropagationDelayModel
~~~~~~~~~~~~~~~~~~~~~~~~~~~

In this model, each call to `PropagationDelayModel::GetDelay()` returns the next value
from the associated :cpp:class:`RandomVariableStream` object, in units of seconds. The random
variable is set by the `Variable` attribute.  For most random variable types (e.g.,
UniformRandomVariable), the propagation delay will change each time the model is called,
from the configured random distribution. One consequence of this is that packet order may not
be preserved over the medium. The mobility models passed in to the `GetDelay` method are not
used in the delay calculation, because distance is not a contributing factor.

This model may also be used to configure a constant propagation delay (constant time), independent of position,
via use of the :cpp:class:`ConstantRandomVariable` and its `Constant` attribute.
For a position-dependent constant propagation speed delay model, look at :cpp:class:`ConstantSpeedPropagationDelayModel`.

Models for vehicular environments
---------------------------------

The 3GPP TR 37.885 [10]_ specifications extends the channel modeling framework
described in TR 38.901 [9]_ to simulate wireless channels in vehicular environments.
The extended framework supports frequencies between 0.5 to 100 GHz and provides
the possibility to simulate urban and highway propagation environments.
To do so, new propagation loss and channel condition models, as well as new
parameters for the fast fading model, are provided.

.. _sec-3gpp-v2v-ch-cond:

Vehicular channel condition models
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

To properly capture channel dynamics in vehicular environments, three different
channel conditions have been identified:

  * LOS (Line Of Sight): represents the case in which the direct path between
    the transmitter and the receiver is not blocked
  * NLOSv (Non Line Of Sight vehicle): when the direct path
    between the transmitter and the receiver is blocked by a vehicle
  * NLOS (Non Line Of Sight): when the direct path is blocked by a building

TR 37.885 includes two models that can be used to determine the condition of
the wireless channel between a pair of nodes, the first for urban and the second
for highway environments.
Each model includes both a deterministic and a stochastic part, and works as
follows:

  1. The model determines the presence of buildings obstructing the direct path
     between the communicating nodes. This is done in a deterministic way, looking at
     the possible interceptions between the direct path and the buildings.
     If the path is obstructed, the channel condition is set to NLOS.
  2. If not, the model determines the presence of vehicles obstructing the
     direct path. This is done using a probabilistic model, which is specific
     for the scenario of interest. If the path is obstructed, the channel
     condition is set to NLOSv, otherwise is set to LOS.

These models have been implemented by extending the interface
:cpp:class:`ChannelConditionModel` with the following classes. They have been included in
the ``building`` module, because they make use of :cpp:class:`Buildings` objects to determine
the presence of obstructions caused by buildings.

  * :cpp:class:`ThreeGppV2vUrbanChannelConditionModel`: implements the model
    described in Table 6.2-1 of TR 37.885 for the urban scenario.
  * :cpp:class:`ThreeGppV2vHighwayChannelConditionModel`: implements the model
    described in Table 6.2-1 of TR 37.885 for the highway scenario.

These models rely on :cpp:class:`Buildings` objects to determine the presence
of obstructing buildings. When considering large scenarios with a large number of
buildings, this process may become computationally demanding and dramatically
increase the simulation time.
To solve this problem, we implemented two fully-probabilistic models
that can be used as an alternative to the ones included in TR 37.885.
These models are based on the work carried out by M. Boban et al. [11]_,
which derived a statistical representation of the three channel conditions,
With the fully-probabilistic models there is no need to determine the presence of blocking
buildings in a deterministic way, and therefore the computational effort is
reduced.
To determine the channel condition, these models account for the propagation
environment, i.e., urban or highway, as well as for the density of vehicles in the
scenario, which can be high, medium, or low.

The classes implementing the fully-probabilistic models are:

  * :cpp:class:`ProbabilisticV2vUrbanChannelConditionModel`: implements the model
    described in M. Boban et al. [11]_ for the urban scenario.
  * :cpp:class:`ProbabilisticV2vHighwayChannelConditionModel`: implements the model
    described in M. Boban et al. [11]_ for the highway scenario.

Both the classes own the attribute "Density", which can be used to select the
proper value depending on the scenario that have to be simulated.
Differently from the hybrid models described above, these classes have been
included in the ``propagation`` module, since they do not have any dependency on the
``building`` module.

**NOTE:** Both the hybrid and the fully-probabilistic models supports the
modeling of outdoor scenarios, no support is provided for the modeling of
indoor scenarios.

Vehicular propagation loss models
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

The propagation models described in TR 37.885 determines the attenuation caused
by path loss and shadowing by considering the propagation environment and the
channel condition.

These models have been implemented by extending the interface
:cpp:class:`ThreeGppPropagationLossModel` with the following classes, which
are part of the ``propagation`` module:

  * :cpp:class:`ThreeGppV2vUrbanPropagationLossModel`: implements the models
    defined in Table 6.2.1-1 of TR 37.885 for the urban scenario.
  * :cpp:class:`ThreeGppV2vHighwayPropagationLossModel`: implements the models
    defined in Table 6.2.1-1 of TR 37.885 for the highway scenario.

As for all the classes extending the interface :cpp:class:`ThreeGppPropagationLossModel`,
they have to be paired with an instance of the class :cpp:class:`ChannelConditionModel`
which is used to determine the channel condition.
This is done by setting the attribute :cpp:class:`ChannelConditionModel`.
To build the channel modeling framework described in TR 37.885,
:cpp:class:`ThreeGppV2vUrbanChannelConditionModel` or
:cpp:class:`ThreeGppV2vHighwayChannelConditionModel` should be used, but users
are allowed to test any other combination.

For a link in the NLOSv condition, the blocker type and the realization of the
additional vehicle blockage loss (TR 37.885 Sec. 6.2.1) are drawn the first
time the link is evaluated in NLOSv and are kept for the lifetime of the model,
including across changes of the channel condition; only the parameters of the
loss follow the current distance and antenna heights of the link.
This differs from the shadow fading of the same link, which is redrawn when
its channel condition changes.

.. _sec-3gpp-v2v-ff:

Vehicular fast fading model
~~~~~~~~~~~~~~~~~~~~~~~~~~~

The fast fading model described in Sec. 6.2.3 of TR 37.885 is based on the one
specified in TR 38.901, whose implementation is provided in the ``spectrum`` module
(see the :ref:`spectrum module documentation <3gpp-fast-fading-model>`).
This model is general and includes different parameters which can
be tuned to simulate multiple propagation environments.
To better model the channel dynamics in vehicular environments, TR 37.885
provides new sets of values for these parameters, specific for
vehicle-to-vehicle transmissions in urban and highway scenarios.
TR 37.885 does not define them for the highway links in NLOS, i.e., blocked by
buildings, so these links use the ones of the urban links in NLOS.
To select the parameters for vehicular scenarios, it is necessary to set
the attribute "Scenario" of the class :cpp:class:`ThreeGppChannelModel` using the value
"V2V-Urban" or "V2V-Highway".

edditionally, TR 37.885 specifies a new equation to compute the Doppler component,
which accounts for the mobility of both nodes, as well as scattering
from the environment.
In particular, the scattering effect is considered by deviating the Doppler
frequency by a random value, whose distribution depends on the parameter :math:`v_{scatt}`.
TR 37.885 specifies that :math:`v_{scatt}` should be set to the maximum speed of the
vehicles in the layout and, if :math:`v_{scatt} = 0`, the scattering effect is not considered.
The Doppler equation is implemented in the class :cpp:class:`ThreeGppSpectrumPropagationLossModel`.
By means of the attribute "vScatt", it is possible to adjust the value of
:math:`v_{scatt} = 0` (by default, the value is set to 0).

Example
~~~~~~~

We implemented the example ``three-gpp-v2v-channel-example.cc`` which shows how to
configure the different classes to simulate wireless propagation in vehicular
scenarios, it can be found in the folder ``examples/channel-models``.

We considered two communicating vehicles moving within the scenario, and
computed the SNR experienced during the entire simulation, with a time
resolution of 10 ms.
The vehicles are equipped with 2x2 antenna arrays modeled using the
:ref:`3GPP antenna model <3gpp-antenna-model>`.
The bearing and the downtilt angles are properly configured and the
optimal beamforming vectors are computed at the beginning of the simulation.

The simulation script accepts the following command line parameters:

  * *frequency*: the operating frequency in Hz
  * *txPow*: the transmission power in dBm
  * *noiseFigure*: the noise figure in dB
  * *scenario*: the simulation scenario, "V2V-Urban" or "V2V-Highway"

The "V2V-Urban" scenario simulates urban environment with a rectangular grid of
buildings. The vehicles moves with a waypoint mobility model. They start from
the same position and travel in the same direction, along the main street.
The first vehicle moves at 60 km/h and the second at 30 km/h.
At a certain point, the first vehicle turns left while the second continues on
the main street.

The "V2V-Highway" scenario simulates an highway environment in which the
two vehicles travel on the same lane, in the same direction, and keep a safety
distance of 20 m. They maintain a constant speed of 140 km/h.

The example generates the output file ``example-output.txt``. Each row of the
file is organized as follows:

``Time[s] TxPosX[m] TxPosY[m] RxPosX[m] RxPosY[m] ChannelState SNR[dB] Pathloss[dB]``

We also provide the bash script ``three-gpp-v2v-channel-example.sh`` which reads the
output file and generates two figures:

  1. map.gif, a GIF representing the simulation scenario and vehicle mobility;
  2. snr.png, which represents the behavior of the SNR.


References
----------

.. [1] Friis, H.T., "A Note on a Simple Transmission Formula," Proceedings of the IRE , vol.34, no.5, pp.254,256, May 1946

.. [2] W. C. Jakes, Microwave Mobile Communications. Piscataway, NJ:IEEE Press, 1994.

.. [3] ZHENG, Yahong Rosa et XIAO, Chengshan. Simulation models with correct statistical properties for Rayleigh fading channels. IEEE Transactions on communications, 2003,
   vol. 51, no 6, p. 920-928.

.. [4] M.Hata, "Empirical formula for propagation loss in land mobile radio
   services", IEEE Trans. on Vehicular Technology, vol. 29, pp. 317-325, 1980

.. [5] “Digital Mobile Radio: COST 231 View on the Evolution Towards 3rd Generation Systems”, Commission of the European Communities, L-2920, Luxembourg, 1989

.. [6]  J.Walfisch and H.L. Bertoni, "A Theoretical model of UHF propagation in urban environments," in IEEE Trans. Antennas Propagat., vol.36, 1988, pp.1788- 1796

.. [7] F.Ikegami, T.Takeuchi, and S.Yoshida, "Theoretical prediction of mean field strength for Urban Mobile Radio", in IEEE Trans. Antennas Propagat., Vol.39, No.3, 1991

.. [8] Sun Kun, Wang Ping, Li Yingze, "Path loss models for suburban scenario at 2.3GHz, 2.6GHz and 3.5GHz",
   in Proc. of the 8th International Symposium on Antennas, Propagation and EM Theory (ISAPE),  Kunming,  China, Nov 2008.

.. [9] 3GPP. 2018. TR 38.901, Study on channel model for frequencies from 0.5 to 100 GHz, V15.0.0. (2018-06).

.. [10] 3GPP. 2019. TR 37.885, Study on evaluation methodology of new Vehicle-to-Everything (V2X) use cases for LTE and NR, V15.3.0. (2019-06).

.. [11]  M. Boban,  X. Gong, and  W. Xu, “Modeling the evolution
   of line-of-sight blockage for V2V channels,” in IEEE 84th Vehicular Technology
   Conference (VTC-Fall), 2016.

.. [12] 3GPP. 2018. TR 38.811, Study on New Radio (NR) to support non-terrestrial networks, V15.4.0. (2020-09).
