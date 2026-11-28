<?php
/**
 * @file
 * Page callbacks and forms for the Beer Game module.
 */

/**
 * JSON callback: previews the customer demand for unsaved settings.
 *
 * Reads the settings from the query string, so facilitators can see the
 * effect of the demand settings as they change them.
 */
function beergame_demand_preview_callback() {
  $settings = beergame_default_settings();
  $scenario = isset($_GET['demand_pattern']) && is_string($_GET['demand_pattern']) ? $_GET['demand_pattern'] : 'step';
  if (!isset(beergame_demand_scenarios()[$scenario])) {
    return MENU_NOT_FOUND;
  }
  if ($scenario == 'surprise') {
    return array('surprise' => TRUE, 'demand' => array());
  }
  $keys = array('demand_initial', 'demand_step', 'demand_step_week', 'demand_variation', 'demand_min', 'demand_max', 'end_week');
  foreach ($keys as $key) {
    if (isset($_GET[$key]) && is_numeric($_GET[$key])) {
      // Keep values in a sensible range so the preview stays cheap.
      $settings[$key] = max(0, min(200, (int) $_GET[$key]));
    }
  }
  $settings['end_week'] = max(1, $settings['end_week']);
  $engine = new BeerGameEngine($settings);
  return array(
    'surprise' => FALSE,
    'sample' => in_array($scenario, array('noisy', 'random')),
    'demand' => $engine->demandSchedule($scenario, $settings['end_week']),
  );
}

/**
 * Returns a game status as a small label.
 *
 * @param string $status
 *   A game status: setup, running, paused or finished.
 *
 * @return string
 *   HTML.
 */
function beergame_status_badge($status) {
  $labels = beergame_status_labels();
  $label = isset($labels[$status]) ? $labels[$status] : $status;
  return '<span class="beergame-status-badge beergame-status-badge-' . backdrop_html_class($status) . '">' . check_plain($label) . '</span>';
}

/**
 * Returns the small line under a game's name that tells games apart.
 *
 * Many games share the default name, so the line says when it was created and,
 * for someone who does not run it, who does.
 *
 * @param BeerGame $game
 *   The game.
 * @param bool $show_facilitator
 *   (optional) Add who runs the game. Defaults to FALSE.
 *
 * @return string
 *   HTML.
 */
function beergame_game_subtitle(BeerGame $game, $show_facilitator = FALSE) {
  $parts = array(t('Created @date', array('@date' => format_date($game->created, 'short'))));
  if ($show_facilitator && ($facilitator = user_load($game->uid))) {
    $parts[] = t('Facilitator: @name', array('@name' => user_format_name($facilitator)));
  }
  return '<div class="beergame-game-subtitle">' . implode(' · ', $parts) . '</div>';
}

/**
 * Wraps part of the list page in a section with its own space.
 *
 * @param array $element
 *   The render array to wrap.
 * @param int $weight
 *   The section's weight.
 *
 * @return array
 *   A render array.
 */
function beergame_list_section(array $element, $weight = 0) {
  return array(
    '#type' => 'container',
    '#attributes' => array('class' => array('beergame-section')),
    '#weight' => $weight,
    'content' => $element,
  );
}

/**
 * Builds the top of the Beer Game page: its picture, what it is, and the
 * button to create a game.
 *
 * @return string
 *   HTML.
 */
function beergame_list_header() {
  $card = beergame_simengine_other_games()['beergame'];
  $text = '<p>' . filter_xss($card['description']) . '</p>';
  if (beergame_facilitator_access()) {
    $text .= '<p class="beergame-create">' . l(t('Create a game'), 'beergame/add', array('attributes' => array('class' => array('button')))) . '</p>';
  }
  $image = theme('image', array(
    'path' => $card['image'],
    'alt' => $card['image alt'],
    'width' => 540,
    'height' => 360,
    'attributes' => array('class' => array('beergame-header-image')),
  ));
  return '<div class="beergame-header beergame-header-has-image">' . $image . '<div class="beergame-header-text">' . $text . '</div></div>';
}

/**
 * Returns a person's part in a game as small labels.
 *
 * @param bool $manage
 *   Whether the person runs the game.
 * @param object|false $position
 *   The person's position in it, with a 'former' property, or FALSE.
 *
 * @return string
 *   HTML.
 */
function beergame_role_badges($manage, $position) {
  $badges = array();
  if ($manage) {
    $badges[] = '<span class="beergame-role-badge beergame-role-badge-facilitating">' . t('Facilitating') . '</span>';
  }
  if ($position) {
    $badges[] = '<span class="beergame-role-badge beergame-role-badge-playing">' . ($position->former ? t('Playing (handed over)') : t('Playing')) . '</span>';
  }
  return implode(' ', $badges);
}

/**
 * Collects the games a person runs or plays in, split into active and
 * finished, for the games list.
 *
 * @param object $account
 *   The person.
 *
 * @return array
 *   Two arrays, 'active' and 'finished', of rows keyed by game ID. Each row
 *   has 'cells' (title, role, status, round and actions, as HTML) and
 *   'deletable' (whether the person may delete the game).
 */
function beergame_my_games($account) {
  $rows = array('active' => array(), 'finished' => array());
  if (!$account->uid) {
    return $rows;
  }
  if (user_access('administer beer games', $account)) {
    $gids = db_query('SELECT gid FROM {beergame_game} ORDER BY created DESC')->fetchCol();
  }
  else {
    $gids = db_query('SELECT DISTINCT g.gid, g.created FROM {beergame_game} g LEFT JOIN {beergame_team} t ON t.gid = g.gid LEFT JOIN {beergame_position} s ON s.tid = t.tid WHERE g.uid = :uid OR s.uid = :seat_uid OR s.former_uid = :former ORDER BY g.created DESC', array(
      ':uid' => $account->uid,
      ':seat_uid' => $account->uid,
      ':former' => $account->uid,
    ))->fetchCol();
  }
  $games = entity_load('beergame_game', $gids);
  foreach ($gids as $gid) {
    if (!isset($games[$gid])) {
      continue;
    }
    $game = $games[$gid];
    $manage = beergame_game_access('update', $game, $account);
    $position = beergame_person_position($game, $account->uid, TRUE);
    if (!$manage && !$position) {
      continue;
    }
    $base = 'beergame/' . $game->gid;
    $over = $game->status == 'finished';
    $team = $position ? beergame_team_load($position->tid) : FALSE;
    if ($team) {
      $round = $team->week;
    }
    else {
      $round = db_query('SELECT MAX(week) FROM {beergame_team} WHERE gid = :gid', array(':gid' => $game->gid))->fetchField();
    }
    $round_text = $round ? $round : '-';


    // Buttons for what the person can do here, then smaller links.
    $buttons = array();
    $links = array();
    if ($position) {
      $buttons[] = l($over ? t('View') : t('Play'), $base . '/play', array('attributes' => array('class' => array('button', 'button-small'))));
    }
    if ($manage) {
      $buttons[] = l(t('Dashboard'), $base, array('attributes' => array('class' => array('button', 'button-small') + ($buttons ? array(2 => 'button-secondary') : array()))));
    }
    if (beergame_game_access('results', $game, $account)) {
      $links[] = l(t('Results'), $base . '/results');
    }
    if ($manage) {
      $links[] = l(t('Edit'), $base . '/edit');
    }
    $deletable = beergame_game_access('delete', $game, $account);
    if ($deletable) {
      $links[] = l(t('Delete'), $base . '/delete');
    }

    $rows[$over ? 'finished' : 'active'][$game->gid] = array(
      'cells' => array(
        'title' => l($game->title, $base . '/details') . beergame_game_subtitle($game, !$manage),
        'role' => beergame_role_badges($manage, $position),
        'status' => beergame_status_badge($game->status),
        'round' => $round_text,
        'actions' => implode(' ', $buttons) . ($links ? ' <span class="beergame-row-links">' . implode(' · ', $links) . '</span>' : ''),
      ),
      'deletable' => $deletable,
    );
  }
  return $rows;
}

/**
 * Page callback: lists the games the current person runs or plays in.
 *
 * Two tables: the games still going, and the finished ones folded away. Each
 * row says whether the person runs the game, plays in it, or both. The rest
 * about a game is on its details page.
 */
function beergame_list_page() {
  global $user;
  $build = array();
  $build['header'] = array(
    '#markup' => beergame_list_header(),
    '#weight' => -20,
  );

  // Deleting asks first: while confirming, show only the question.
  $finished_form = backdrop_get_form('beergame_facilitating_form');
  if (isset($finished_form['confirm'])) {
    return $finished_form;
  }

  $games = beergame_my_games($user);
  $header = array(t('Game'), t('You are'), t('Status'), t('Week'), '');
  $active = array();
  foreach ($games['active'] as $row) {
    $active[] = array_values($row['cells']);
  }
  if ($active || !$games['finished']) {
    $build['active'] = beergame_list_section(array(
      '#theme' => 'table',
      '#caption' => t('Active games'),
      '#header' => $header,
      '#rows' => $active,
      '#empty' => beergame_facilitator_access()
        ? t('You have no active games. Create one with the button above.')
        : t('You are not in any active game. Your facilitator will give you a position.'),
    ), 0);
  }
  if ($games['finished']) {
    $build['finished'] = beergame_list_section($finished_form, 5);
  }
  return $build;
}

/**
 * Page callback: the details of one game, for the people in it.
 *
 * What the games list leaves out: who runs it, when it was made, the person's
 * team and position, and what it has cost so far.
 *
 * @param BeerGame $game
 *   The game.
 */
function beergame_game_details_page(BeerGame $game) {
  global $user;
  $facilitator = user_load($game->uid);
  $role_labels = beergame_role_labels();

  $details = array();
  $details[t('Facilitator')] = $facilitator ? check_plain(user_format_name($facilitator)) : '';
  $details[t('Status')] = beergame_status_badge($game->status);
  $details[t('Created')] = format_date($game->created, 'long');
  if ($game->uid == $user->uid) {
    $details[t('You are')] = t('Facilitator');
  }
  $person = beergame_person_position($game, $user->uid, TRUE);
  if ($person) {
    $team = beergame_team_load($person->tid);
    $details[t('You are')] = ($game->uid == $user->uid ? t('Facilitator') . '; ' : '') . check_plain($role_labels[$person->role]) . ($person->former ? ' ' . t('(handed over)') : '');
    $details[t('Team')] = check_plain($team->name);
    $details[t('Week')] = $team->week ? $team->week : '-';
    // Knowing the scenario would give the game away, so players only see it
    // once the game is over.
    $details[t('Scenario')] = $game->status == 'finished' ? check_plain(beergame_demand_scenario_label($game)) : t('Revealed at the end');
    $position_cost = db_query('SELECT SUM(cost) FROM {beergame_log} WHERE tid = :tid AND role = :role', array(':tid' => $person->tid, ':role' => $person->role))->fetchField();
    $team_cost = db_query('SELECT SUM(cost) FROM {beergame_log} WHERE tid = :tid', array(':tid' => $person->tid))->fetchField();
    $weeks_played = db_query('SELECT MAX(week) FROM {beergame_log} WHERE tid = :tid', array(':tid' => $person->tid))->fetchField();
    $details[t('Your cost')] = isset($position_cost) ? '$' . number_format($position_cost, 2) : '-';
    $details[t('Team cost')] = isset($team_cost) ? '$' . number_format($team_cost, 2) : '-';
    // Shown once the game is over, like the scenario.
    $details[t('Computers alone')] = $game->status == 'finished' && $weeks_played ? '$' . number_format(array_sum(beergame_benchmark($game, (int) $weeks_played)), 2) : '-';
  }
  $items = '';
  foreach ($details as $label => $value) {
    $items .= '<div><dt>' . $label . '</dt><dd>' . $value . '</dd></div>';
  }
  $build['details'] = array(
    '#markup' => '<dl class="beergame-details">' . $items . '</dl>',
  );

  $links = array();
  if (beergame_game_access('play', $game)) {
    $links[] = l($game->status == 'finished' ? t('View') : t('Play'), 'beergame/' . $game->id() . '/play', array('attributes' => array('class' => array('button'))));
  }
  if (beergame_game_access('update', $game)) {
    $links[] = l(t('Dashboard'), 'beergame/' . $game->id(), array('attributes' => array('class' => array('button', 'button-secondary'))));
  }
  if (beergame_game_access('results', $game)) {
    $links[] = l(t('Results'), 'beergame/' . $game->id() . '/results', array('attributes' => array('class' => array('button', 'button-secondary'))));
  }
  $links[] = l(t('All Beer Game games'), 'beergame');
  $build['links'] = array(
    '#markup' => '<p class="beergame-details-links">' . implode(' ', $links) . '</p>',
  );
  return $build;
}

/**
 * Form constructor for the finished games a person runs or played in.
 *
 * Lists the games with checkboxes so several can be deleted at once. After
 * "Delete selected games" the form rebuilds as a confirmation step.
 *
 * @see beergame_facilitating_form_submit()
 * @see beergame_facilitating_form_delete_submit()
 */
function beergame_facilitating_form($form, &$form_state) {
  global $user;

  if (!empty($form_state['delete_gids'])) {
    $games = entity_load('beergame_game', $form_state['delete_gids']);
    $items = array();
    foreach ($games as $game) {
      // Many games share the default title, so the date tells them apart.
      $items[] = t('%title, created @created', array('%title' => $game->title, '@created' => format_date($game->created, 'short')));
    }
    $form['games'] = array(
      '#theme' => 'item_list',
      '#items' => $items,
    );
    $form['#submit'] = array('beergame_facilitating_form_delete_submit');
    return confirm_form(
      $form,
      format_plural(count($games), 'Are you sure you want to delete this game?', 'Are you sure you want to delete these @count games?'),
      'beergame',
      t('All teams and their week-by-week results will be deleted. This cannot be undone.'),
      t('Delete'),
      t('Cancel')
    );
  }

  $games = beergame_my_games($user);
  $finished = $games['finished'];
  if (!$finished) {
    return $form;
  }

  // The finished games, folded away. Only games the person may delete have a
  // box to tick; the button to delete them is quiet and off until one is.
  $header = array(
    'title' => t('Game'),
    'role' => t('You are'),
    'status' => t('Status'),
    'round' => t('Week'),
    'actions' => '',
  );
  $options = array();
  $deletable = FALSE;
  foreach ($finished as $gid => $row) {
    $options[$gid] = $row['cells'];
    if ($row['deletable']) {
      $deletable = TRUE;
    }
    else {
      $options[$gid]['#disabled'] = TRUE;
    }
  }
  $form['finished'] = array(
    '#type' => 'details',
    '#summary' => format_plural(count($finished), 'Finished games (1)', 'Finished games (@count)'),
    '#open' => FALSE,
  );
  if ($deletable) {
    $form['finished']['games'] = array(
      '#type' => 'tableselect',
      '#header' => $header,
      '#options' => $options,
    );
    $form['finished']['actions'] = array('#type' => 'actions');
    $form['finished']['actions']['delete'] = array(
      '#type' => 'submit',
      '#value' => t('Delete selected games'),
      '#attributes' => array('class' => array('button-secondary', 'beergame-delete-selected')),
    );
    $form['#attached']['js'][] = backdrop_get_path('module', 'beergame') . '/js/beergame.list.js';
  }
  else {
    $rows = array();
    foreach ($finished as $row) {
      $rows[] = array_values($row['cells']);
    }
    $form['finished']['table'] = array(
      '#theme' => 'table',
      '#header' => array_values($header),
      '#rows' => $rows,
    );
  }
  return $form;
}

/**
 * Form validation handler for beergame_facilitating_form().
 */
function beergame_facilitating_form_validate($form, &$form_state) {
  if (empty($form_state['delete_gids']) && !array_filter($form_state['values']['games'])) {
    form_set_error('games', t('Select at least one game to delete.'));
  }
}

/**
 * Form submission handler for beergame_facilitating_form().
 *
 * Moves on to the confirmation step with the selected games.
 */
function beergame_facilitating_form_submit($form, &$form_state) {
  $form_state['delete_gids'] = array_keys(array_filter($form_state['values']['games']));
  $form_state['rebuild'] = TRUE;
}

/**
 * Form submission handler for the confirmation step of the games form.
 */
function beergame_facilitating_form_delete_submit($form, &$form_state) {
  $gids = array();
  // Check each game again, in case access changed since it was selected.
  foreach (entity_load('beergame_game', $form_state['delete_gids']) as $game) {
    if (beergame_game_access('delete', $game)) {
      $gids[] = $game->gid;
    }
  }
  if ($gids) {
    entity_delete_multiple('beergame_game', $gids);
    watchdog('beergame', 'Deleted @count games.', array('@count' => count($gids)));
    backdrop_set_message(format_plural(count($gids), 'Deleted 1 game.', 'Deleted @count games.'));
  }
  $form_state['redirect'] = 'beergame';
}

/**
 * Page callback: creates a new game.
 */
function beergame_game_add_page() {
  global $user;
  $game = new BeerGame(array(
    'uid' => $user->uid,
    'settings' => beergame_default_settings(),
  ));
  backdrop_set_title(t('Create a game'));
  return backdrop_get_form('beergame_game_form', $game);
}

/**
 * Builds the form elements for game settings.
 *
 * Shared by the game form and the default settings form.
 *
 * @param array $settings
 *   Current settings values.
 *
 * @return array
 *   Form elements keyed by setting name.
 */
function beergame_settings_elements(array $settings) {
  $integer = array('#type' => 'number', '#min' => 0, '#step' => 1, '#size' => 6);
  $elements['demand'] = array(
    '#type' => 'fieldset',
    '#title' => t('Customer demand'),
    '#description' => t('Only the retailer ever sees customer demand.'),
  );
  // The scenario choice sits on the left and its settings on the right.
  // Markup wrappers are used rather than containers so the submitted values
  // keep their flat structure.
  $scenario_is = function (array $scenarios) {
    $values = array();
    foreach ($scenarios as $scenario) {
      $values[] = array('value' => $scenario);
    }
    return array(
      'visible' => array(':input[name$="[demand_pattern]"]' => $values),
    );
  };
  $elements['demand']['demand_pattern'] = array(
    '#type' => 'radios',
    '#title' => t('Demand scenario'),
    '#options' => array(),
    '#default_value' => $settings['demand_pattern'],
    '#prefix' => '<div class="beergame-demand-layout"><div class="beergame-demand-choice">',
    '#suffix' => '</div><div class="beergame-demand-options"><h3 class="beergame-demand-options-title">' . t('Scenario settings') . '</h3>',
  );
  foreach (beergame_demand_scenarios() as $key => $scenario) {
    $elements['demand']['demand_pattern']['#options'][$key] = $scenario['label'];
    $elements['demand']['demand_pattern'][$key]['#description'] = $scenario['description'];
  }
  $elements['demand']['demand_initial'] = array(
    '#title' => t('Cases per week at the start'),
    '#default_value' => $settings['demand_initial'],
  ) + $integer;
  $elements['demand']['demand_step_week'] = array(
    '#title' => t('Week demand starts to change'),
    '#default_value' => $settings['demand_step_week'],
    '#min' => 1,
  ) + $integer;
  $elements['demand']['demand_step'] = array(
    '#title' => t('Cases per week after the step'),
    '#description' => t('Used by Classic step, including when Surprise me picks it.'),
    '#default_value' => $settings['demand_step'],
    '#states' => $scenario_is(array('step', 'surprise')),
  ) + $integer;
  $elements['demand']['demand_variation'] = array(
    '#title' => t('Largest change per week (cases)'),
    '#description' => t('Used by Random drift, including when Surprise me picks it. Each week demand rises or falls by a random amount up to this many cases.'),
    '#default_value' => $settings['demand_variation'],
    '#states' => $scenario_is(array('random', 'surprise')),
  ) + $integer;
  $elements['demand']['demand_min'] = array(
    '#title' => t('Lowest demand (cases per week)'),
    '#description' => t('Demand always stays between the lowest and highest demand.'),
    '#default_value' => $settings['demand_min'],
  ) + $integer;
  $elements['demand']['demand_max'] = array(
    '#title' => t('Highest demand (cases per week)'),
    '#default_value' => $settings['demand_max'],
    '#min' => 1,
    '#suffix' => '<div class="beergame-demand-preview" aria-live="polite"></div></div></div>',
  ) + $integer;
  $path = backdrop_get_path('module', 'beergame');
  $elements['demand']['#attached'] = array(
    'library' => array(array('system', 'jquery.once')),
    'js' => array(
      $path . '/js/beergame.chart.js',
      $path . '/js/beergame.preview.js',
      array(
        'type' => 'setting',
        'data' => array(
          'beergamePreview' => array(
            'url' => url('beergame/demand-preview'),
            'labels' => array(
              'title' => t('Preview: customer demand'),
              'demand' => t('Customer orders'),
              'week' => t('Week'),
              'sample' => t('One possible run. The actual demand is drawn at random when the game starts.'),
              'surprise' => t('A scenario is picked at random when the game starts, so there is nothing to preview.'),
              'error' => t('The preview could not be loaded.'),
            ),
          ),
        ),
      ),
    ),
  );

  $elements['length'] = array(
    '#type' => 'fieldset',
    '#title' => t('Game length'),
  );
  $elements['length']['announced_weeks'] = array(
    '#title' => t('Weeks announced to players'),
    '#description' => t('Players are told the game lasts this long, so they do not run down their stock as the end approaches.'),
    '#default_value' => $settings['announced_weeks'],
    '#min' => 1,
  ) + $integer;
  $elements['length']['end_week'] = array(
    '#title' => t('Week the game actually ends'),
    '#default_value' => $settings['end_week'],
    '#min' => 1,
  ) + $integer;

  $elements['timer'] = array(
    '#type' => 'fieldset',
    '#title' => t('Timer'),
  );
  $elements['timer']['week_seconds'] = array(
    '#title' => t('Seconds per week'),
    '#description' => t('Leave at 0 for no timer. The timer only runs once you start it from the game dashboard. Anyone who has not ordered when time runs out repeats their order from the previous week.'),
    '#default_value' => $settings['week_seconds'],
  ) + $integer;

  $elements['board'] = array(
    '#type' => 'fieldset',
    '#title' => t('Player board'),
  );
  $elements['board']['animations'] = array(
    '#type' => 'checkbox',
    '#title' => t('Animate the supply chain between weeks'),
    '#description' => t('A truck brings each player\'s beer and an envelope carries their order. Players can still turn animations off for themselves.'),
    '#default_value' => $settings['animations'],
  );
  $elements['board']['order_chart'] = array(
    '#type' => 'checkbox',
    '#title' => t('Show each player a chart of their orders'),
    '#description' => t('A small chart above Past weeks compares the orders a player receives with the orders they place. It makes swings easy to spot during play, which can take some of the surprise out of the debrief.'),
    '#default_value' => $settings['order_chart'],
  );

  $elements['starting'] = array(
    '#type' => 'fieldset',
    '#title' => t('Starting position'),
    '#description' => t('Every position starts in balance: the same inventory, and the same amount in every delivery, order and production slot.'),
  );
  $elements['starting']['starting_inventory'] = array(
    '#title' => t('Starting inventory (cases)'),
    '#default_value' => $settings['starting_inventory'],
  ) + $integer;
  $elements['starting']['pipeline_initial'] = array(
    '#title' => t('Cases in each delay slot'),
    '#default_value' => $settings['pipeline_initial'],
  ) + $integer;

  $elements['delays'] = array(
    '#type' => 'fieldset',
    '#title' => t('Delays (weeks)'),
  );
  $elements['delays']['order_delay'] = array(
    '#title' => t('Order delay'),
    '#description' => t('Time for an order to reach the supplier.'),
    '#default_value' => $settings['order_delay'],
    '#min' => 1,
  ) + $integer;
  $elements['delays']['shipping_delay'] = array(
    '#title' => t('Shipping delay'),
    '#description' => t('Time for beer to reach the customer.'),
    '#default_value' => $settings['shipping_delay'],
    '#min' => 1,
  ) + $integer;
  $elements['delays']['production_request_delay'] = array(
    '#title' => t('Production request delay'),
    '#description' => t('Time for the factory\'s order to reach the brewery.'),
    '#default_value' => $settings['production_request_delay'],
    '#min' => 1,
  ) + $integer;
  $elements['delays']['production_delay'] = array(
    '#title' => t('Production delay'),
    '#description' => t('Time to brew beer.'),
    '#default_value' => $settings['production_delay'],
    '#min' => 1,
  ) + $integer;

  $elements['costs'] = array(
    '#type' => 'fieldset',
    '#title' => t('Costs per case per week'),
  );
  $elements['costs']['holding_cost'] = array(
    '#type' => 'number',
    '#title' => t('Inventory'),
    '#default_value' => $settings['holding_cost'],
    '#min' => 0,
    '#step' => 0.01,
    '#size' => 6,
  );
  $elements['costs']['backlog_cost'] = array(
    '#type' => 'number',
    '#title' => t('Backlog'),
    '#default_value' => $settings['backlog_cost'],
    '#min' => 0,
    '#step' => 0.01,
    '#size' => 6,
  );
  return $elements;
}

/**
 * Flattens submitted settings values from beergame_settings_elements().
 *
 * @param array $values
 *   Values from the settings element tree.
 *
 * @return array
 *   Settings keyed by name.
 */
function beergame_settings_values(array $values) {
  $settings = array();
  foreach ($values as $group) {
    foreach ($group as $key => $value) {
      if ($key == 'demand_pattern') {
        $settings[$key] = $value;
      }
      else {
        $settings[$key] = in_array($key, array('holding_cost', 'backlog_cost')) ? (float) $value : (int) $value;
      }
    }
  }
  return $settings;
}

/**
 * Validates submitted game settings.
 *
 * @param array $settings
 *   Settings keyed by name.
 * @param string $parent
 *   The form element name holding the settings, used to flag errors.
 */
function beergame_settings_validate(array $settings, $parent) {
  if ($settings['demand_min'] > $settings['demand_max']) {
    form_set_error($parent . '][demand][demand_max', t('The highest demand cannot be lower than the lowest demand.'));
  }
  if ($settings['end_week'] > $settings['announced_weeks']) {
    form_set_error($parent . '][length][end_week', t('The game cannot end after the number of weeks announced to players.'));
  }
}

/**
 * Form constructor for creating and editing a game.
 *
 * @param BeerGame $game
 *   The game.
 *
 * @see beergame_game_form_validate()
 * @see beergame_game_form_submit()
 */
function beergame_game_form($form, &$form_state, BeerGame $game) {
  $form_state['game'] = $game;
  $setup = $game->status == 'setup';
  $teams = array_values(beergame_teams_load($game));

  $form['title'] = array(
    '#type' => 'textfield',
    '#title' => t('Game name'),
    '#default_value' => $game->title ? $game->title : t('Beer Game, @date', array('@date' => format_date(REQUEST_TIME, 'custom', 'M j, Y g:ia'))),
    '#required' => TRUE,
    '#maxlength' => 255,
  );

  if (isset($form_state['values']['team_count'])) {
    $team_count = (int) $form_state['values']['team_count'];
  }
  else {
    $team_count = max(1, count($teams));
  }
  $form['team_count'] = array(
    '#type' => 'select',
    '#title' => t('Number of teams'),
    '#description' => $setup ? t('Each team is one supply chain of four positions. Teams compete for the lowest total cost.') : t('Teams cannot be added or removed once the game has started.'),
    '#options' => backdrop_map_assoc(range(1, 12)),
    '#default_value' => $team_count,
    '#disabled' => !$setup,
    '#ajax' => array(
      'callback' => 'beergame_game_form_teams_ajax',
      'wrapper' => 'beergame-teams',
    ),
  );

  $form['teams'] = array(
    '#type' => 'container',
    '#tree' => TRUE,
    '#prefix' => '<div id="beergame-teams">',
    '#suffix' => '</div>',
  );
  $form['teams']['help'] = array(
    '#type' => 'help',
    '#markup' => t('Enter the username of the person playing each position. Leave a position blank to have autoplay play it. People need the "Play Beer Games" permission.'),
  );
  for ($i = 0; $i < $team_count; $i++) {
    $team = isset($teams[$i]) ? $teams[$i] : NULL;
    $form['teams'][$i] = array(
      '#type' => 'fieldset',
      '#title' => t('Team @number', array('@number' => $i + 1)),
      '#attributes' => array('class' => array('beergame-team-fieldset')),
    );
    $form['teams'][$i]['tid'] = array(
      '#type' => 'value',
      '#value' => $team ? $team->tid : NULL,
    );
    $form['teams'][$i]['name'] = array(
      '#type' => 'textfield',
      '#title' => t('Brewery name'),
      '#default_value' => $team ? $team->name : t('Team @number', array('@number' => $i + 1)),
      '#required' => TRUE,
      '#maxlength' => 128,
    );
    foreach (beergame_role_labels() as $role => $label) {
      $default = '';
      if ($team && $team->positions[$role]->uid) {
        $account = user_load($team->positions[$role]->uid);
        $default = $account ? $account->name : '';
      }
      $form['teams'][$i][$role] = array(
        '#type' => 'textfield',
        '#title' => $label,
        '#default_value' => $default,
        '#autocomplete_path' => 'beergame/autocomplete',
        '#maxlength' => 60,
        '#attributes' => array('placeholder' => t('Autoplay')),
      );
    }
  }

  $form['settings'] = array(
    '#type' => 'fieldset',
    '#title' => t('Game settings'),
    '#description' => $setup ? t('The defaults follow the classic game.') : t('Settings cannot be changed once the game has started.'),
    '#collapsible' => TRUE,
    '#collapsed' => TRUE,
    '#tree' => TRUE,
    '#disabled' => !$setup,
  );
  $form['settings'] += beergame_settings_elements($game->settings + beergame_default_settings());

  $form['actions'] = array('#type' => 'actions');
  $form['actions']['submit'] = array(
    '#type' => 'submit',
    '#value' => t('Save game'),
  );
  if ($game->id()) {
    $form['actions']['cancel'] = array(
      '#type' => 'link',
      '#title' => t('Cancel'),
      '#href' => 'beergame/' . $game->id(),
    );
  }
  return $form;
}

/**
 * AJAX callback: returns the team fieldsets after the team count changes.
 */
function beergame_game_form_teams_ajax($form, &$form_state) {
  return $form['teams'];
}

/**
 * Form validation handler for beergame_game_form().
 *
 * @see beergame_game_form_submit()
 */
function beergame_game_form_validate($form, &$form_state) {
  $seen = array();
  $form_state['beergame_uids'] = array();
  foreach (element_children($form['teams']) as $i) {
    if (!is_numeric($i)) {
      continue;
    }
    foreach (array_keys(beergame_role_labels()) as $role) {
      $name = trim($form_state['values']['teams'][$i][$role]);
      $uid = 0;
      if ($name !== '') {
        $account = user_load_by_name($name);
        if (!$account) {
          form_set_error('teams][' . $i . '][' . $role, t('There is no account named %name.', array('%name' => $name)));
          continue;
        }
        if (isset($seen[$account->uid])) {
          form_set_error('teams][' . $i . '][' . $role, t('%name already has a position in this game. Each person can play one position.', array('%name' => $name)));
          continue;
        }
        $seen[$account->uid] = TRUE;
        $uid = $account->uid;
      }
      $form_state['beergame_uids'][$i][$role] = $uid;
    }
  }
  if ($form_state['game']->status == 'setup') {
    beergame_settings_validate(beergame_settings_values($form_state['values']['settings']), 'settings');
  }
}

/**
 * Form submission handler for beergame_game_form().
 *
 * @see beergame_game_form_validate()
 */
function beergame_game_form_submit($form, &$form_state) {
  $game = $form_state['game'];
  $setup = $game->status == 'setup';
  $is_new = $game->isNew();
  $game->title = $form_state['values']['title'];
  if ($setup) {
    $game->settings = beergame_settings_values($form_state['values']['settings']);
  }
  $game->save();

  $kept = array();
  foreach (element_children($form['teams']) as $i) {
    if (!is_numeric($i)) {
      continue;
    }
    $values = $form_state['values']['teams'][$i];
    $transaction = db_transaction();
    if ($values['tid']) {
      // Lock and reload, so a running game's state is not overwritten.
      db_query('SELECT tid FROM {beergame_team} WHERE tid = :tid FOR UPDATE', array(':tid' => $values['tid']));
      $team = beergame_team_load($values['tid']);
    }
    else {
      $team = (object) array('gid' => $game->id(), 'week' => 0, 'status' => 'ready', 'state' => array(), 'positions' => array());
      foreach (array_keys(beergame_role_labels()) as $role) {
        $team->positions[$role] = (object) array('uid' => 0, 'pending_order' => NULL, 'former_uid' => 0);
      }
    }
    $team->name = $values['name'];
    foreach ($form_state['beergame_uids'][$i] as $role => $uid) {
      if ($team->positions[$role]->uid != $uid) {
        if ($team->positions[$role]->uid && $team->status != 'ready') {
          // Let the person who played so far keep following the game.
          $team->positions[$role]->former_uid = $team->positions[$role]->uid;
        }
        $team->positions[$role]->uid = $uid;
        $team->positions[$role]->pending_order = NULL;
      }
    }
    beergame_team_save($team);
    $kept[] = $team->tid;
    if ($team->status == 'playing') {
      // A position may have been handed to the computer.
      beergame_team_advance($game, $team->tid);
    }
    unset($transaction);
  }

  if ($setup) {
    foreach (beergame_teams_load($game) as $tid => $team) {
      if (!in_array($tid, $kept)) {
        beergame_team_delete($tid);
      }
    }
  }
  backdrop_static_reset('beergame_person_position');

  backdrop_set_message($is_new ? t('The game %title has been created.', array('%title' => $game->title)) : t('The game %title has been saved.', array('%title' => $game->title)));
  $form_state['redirect'] = 'beergame/' . $game->id();
}

/**
 * Form constructor for deleting a game.
 *
 * @param BeerGame $game
 *   The game.
 */
function beergame_game_delete_form($form, &$form_state, BeerGame $game) {
  $form_state['game'] = $game;
  return confirm_form(
    $form,
    t('Are you sure you want to delete the game %title?', array('%title' => $game->title)),
    'beergame/' . $game->id(),
    t('All teams and their week-by-week results will be deleted. This cannot be undone.'),
    t('Delete'),
    t('Cancel')
  );
}

/**
 * Form submission handler for beergame_game_delete_form().
 */
function beergame_game_delete_form_submit($form, &$form_state) {
  $game = $form_state['game'];
  $game->delete();
  backdrop_set_message(t('The game %title has been deleted.', array('%title' => $game->title)));
  $form_state['redirect'] = 'beergame';
}

/**
 * Form constructor for resetting a game to setup.
 *
 * @param BeerGame $game
 *   The game.
 */
function beergame_game_reset_form($form, &$form_state, BeerGame $game) {
  $form_state['game'] = $game;
  return confirm_form(
    $form,
    t('Are you sure you want to reset the game %title?', array('%title' => $game->title)),
    'beergame/' . $game->id(),
    t('Every week played so far will be deleted, and the game goes back to setting up. Teams, the people in each position and the settings are kept, so you can change them and start again. A "Surprise me" scenario is picked again when the game restarts. This cannot be undone.'),
    t('Reset game'),
    t('Cancel')
  );
}

/**
 * Form submission handler for beergame_game_reset_form().
 */
function beergame_game_reset_form_submit($form, &$form_state) {
  $game = $form_state['game'];
  beergame_game_reset($game);
  backdrop_set_message(t('The game %title has been reset. Change the teams or settings if you like, then start it again.', array('%title' => $game->title)));
  $form_state['redirect'] = 'beergame/' . $game->id();
}

/**
 * Page callback: the game page.
 *
 * Facilitators see the dashboard; players are sent to their board.
 *
 * @param BeerGame $game
 *   The game.
 */
function beergame_game_page(BeerGame $game) {
  if (!beergame_game_access('update', $game)) {
    backdrop_goto('beergame/' . $game->id() . '/play');
  }
  beergame_timer_check($game);
  $status_labels = beergame_status_labels();
  $settings = $game->engine()->getSettings();

  $items = array(
    t('Status: <strong id="beergame-status">@status</strong>', array('@status' => $status_labels[$game->status])),
    t('Players are told the game lasts @announced weeks; it ends after week @end.', array('@announced' => $settings['announced_weeks'], '@end' => $settings['end_week'])),
    // Hidden along with the other game details while presenting.
    array('data' => beergame_demand_summary($game), 'class' => array('beergame-detail')),
  );
  if ($settings['week_seconds']) {
    $items[] = empty($game->settings['timer_running'])
      ? t('Timer: @seconds seconds a week, not running.', array('@seconds' => $settings['week_seconds']))
      : t('Timer: @seconds seconds a week, running.', array('@seconds' => $settings['week_seconds']));
  }
  $build['summary'] = array(
    '#theme' => 'item_list',
    '#items' => $items,
    '#attributes' => array('class' => array('beergame-summary')),
  );
  $build['controls'] = backdrop_get_form('beergame_control_form', $game);
  $build['teams'] = array(
    '#type' => 'container',
    '#attributes' => array('id' => 'beergame-monitor'),
    'table' => beergame_monitor_table($game),
  );
  $build['charts'] = array(
    '#type' => 'container',
    '#attributes' => array('id' => 'beergame-live-charts', 'class' => array('beergame-live-charts', 'beergame-detail')),
  );
  $build['#attached']['js'][] = backdrop_get_path('module', 'beergame') . '/js/beergame.chart.js';
  $build['#attached']['js'][] = backdrop_get_path('module', 'beergame') . '/js/beergame.dashboard.js';
  $build['#attached']['library'][] = array('system', 'jquery.once');
  $build['#attached']['js'][] = array(
    'type' => 'setting',
    'data' => array(
      'beergame' => array(
        'monitorUrl' => url('beergame/' . $game->id() . '/monitor'),
        'status' => $game->status,
        'charts' => beergame_monitor_charts($game),
        'roleLabels' => beergame_role_labels(),
        'labels' => array(
          'heading' => t('How the game is going'),
          'orders' => t('Orders placed'),
          'inventory' => t('Effective inventory (backlog shown below zero)'),
          'customers' => t('Customers'),
          'week' => t('Week'),
          'empty' => t('Charts appear here once the first week has been played.'),
          'hide' => t('Hide game details'),
          'show' => t('Show game details'),
          'hideTitle' => t('Hide customer demand, inventory, orders and charts, for example while sharing your screen with players.'),
        ),
        'hideIcons' => array(
          'hide' => icon('eye-slash', array('attributes' => array('width' => 18, 'height' => 18, 'aria-hidden' => 'true'))),
          'show' => icon('eye', array('attributes' => array('width' => 18, 'height' => 18, 'aria-hidden' => 'true'))),
        ),
        'pollInterval' => (int) config_get('beergame.settings', 'poll_interval') * 1000,
      ),
    ),
  );
  return $build;
}

/**
 * Builds the facilitator's table of team progress.
 *
 * @param BeerGame $game
 *   The game.
 *
 * @return array
 *   A render array.
 */
function beergame_monitor_table(BeerGame $game) {
  $settings = $game->engine()->getSettings();
  $role_labels = beergame_role_labels();
  $header = array(t('Team'), t('Week'));
  foreach ($role_labels as $label) {
    $header[] = $label;
  }
  $header[] = t('Team cost');
  if ($settings['week_seconds']) {
    $header[] = t('Time left');
  }

  $rows = array();
  foreach (beergame_teams_load($game) as $team) {
    $row = array(
      check_plain($team->name),
      $team->week ? t('@week of @end', array('@week' => $team->week, '@end' => $settings['end_week'])) : '-',
    );
    $cost = 0;
    foreach ($team->positions as $role => $position) {
      if (!empty($team->state['positions'][$role])) {
        $cost += $team->state['positions'][$role]['cost_total'];
      }
      $cell = '<span class="beergame-player">' . check_plain(beergame_position_player_name($position)) . '</span>';
      if ($team->status == 'playing' && $position->uid) {
        if (isset($position->pending_order)) {
          $cell .= ' <span class="beergame-badge beergame-badge-ready">' . icon('check-circle', array('attributes' => array('width' => 16, 'height' => 16))) . t('Ordered') . '</span>';
        }
        else {
          $cell .= ' <span class="beergame-badge beergame-badge-waiting">' . icon('hourglass', array('attributes' => array('width' => 16, 'height' => 16))) . t('Deciding') . '</span>';
        }
        $cell .= '<br>' . l(t('Turn on autoplay'), 'beergame/' . $game->id() . '/computer/' . $team->tid . '/' . $role, array(
          'query' => array('token' => backdrop_get_token('beergame-computer-' . $team->tid . '-' . $role)),
          'attributes' => array('class' => array('beergame-takeover')),
        ));
      }
      if (!empty($team->state['positions'][$role])) {
        $values = $team->state['positions'][$role];
        $cell .= '<div class="beergame-detail beergame-position-detail">';
        $cell .= $values['backlog']
          ? '<span class="beergame-detail-backlog">' . t('Backlog @count', array('@count' => $values['backlog'])) . '</span>'
          : t('Inventory @count', array('@count' => $values['inventory']));
        $cell .= ' · ' . t('Last order @count', array('@count' => $values['last_order'])) . '</div>';
      }
      $row[] = $cell;
    }
    $row[] = $team->state ? '$' . number_format($cost, 2) : '-';
    if ($settings['week_seconds']) {
      $seconds_left = beergame_timer_seconds_left($game, $team);
      if ($seconds_left !== NULL) {
        $row[] = format_string('@minutes:@seconds', array('@minutes' => floor($seconds_left / 60), '@seconds' => sprintf('%02d', $seconds_left % 60)));
      }
      else {
        $row[] = ($team->status == 'playing' && $game->status != 'finished') ? t('Not started') : '-';
      }
    }
    $rows[] = array(
      'data' => $row,
      'class' => array('beergame-team-' . $team->status),
    );
  }
  return array(
    '#theme' => 'table',
    '#header' => $header,
    '#rows' => $rows,
    '#empty' => t('No teams yet. <a href="@url">Edit the game</a> to add teams.', array('@url' => url('beergame/' . $game->id() . '/edit'))),
    '#attributes' => array('class' => array('beergame-monitor-table')),
  );
}

/**
 * Form constructor for the facilitator's game controls.
 *
 * @param BeerGame $game
 *   The game.
 */
function beergame_control_form($form, &$form_state, BeerGame $game) {
  $form_state['game'] = $game;
  $form['actions'] = array('#type' => 'actions');
  switch ($game->status) {
    case 'setup':
      if (!empty($form_state['beergame_confirm_autoplay'])) {
        // Nobody is in a position: starting would play the whole game at once.
        $form['warning'] = array(
          '#type' => 'help',
          '#markup' => t('Nobody is assigned to a position yet, so autoplay would play every week at once and the game would finish straight away. <a href="@edit">Edit the game</a> to add people, or start anyway for a quick demonstration.', array('@edit' => url('beergame/' . $game->id() . '/edit'))),
          '#weight' => -10,
        );
        $form['actions']['start'] = array(
          '#type' => 'submit',
          '#value' => t('Start with autoplay only'),
          '#submit' => array('beergame_control_form_start'),
        );
        $form['actions']['edit'] = array(
          '#type' => 'link',
          '#title' => t('Edit the game'),
          '#href' => 'beergame/' . $game->id() . '/edit',
          '#attributes' => array('class' => array('button', 'button-secondary')),
        );
      }
      else {
        $form['actions']['start'] = array(
          '#type' => 'submit',
          '#value' => t('Start game'),
          '#submit' => array('beergame_control_form_start'),
        );
      }
      break;

    case 'running':
      $form['actions']['pause'] = array(
        '#type' => 'submit',
        '#value' => t('Pause'),
        '#submit' => array('beergame_control_form_pause'),
      );
      break;

    case 'paused':
      $form['actions']['resume'] = array(
        '#type' => 'submit',
        '#value' => t('Resume'),
        '#submit' => array('beergame_control_form_resume'),
      );
      break;
  }
  $week_seconds = $game->engine()->getSettings()['week_seconds'];
  if ($week_seconds && in_array($game->status, array('running', 'paused'))) {
    if (empty($game->settings['timer_running'])) {
      $form['actions']['timer_start'] = array(
        '#type' => 'submit',
        '#value' => t('Start timer'),
        '#submit' => array('beergame_control_form_timer_start'),
        '#access' => $game->status == 'running',
      );
    }
    else {
      $form['actions']['timer_stop'] = array(
        '#type' => 'submit',
        '#value' => t('Stop timer'),
        '#submit' => array('beergame_control_form_timer_stop'),
        '#attributes' => array('class' => array('button-secondary')),
      );
    }
  }
  if (in_array($game->status, array('running', 'paused'))) {
    $form['actions']['end'] = array(
      '#type' => 'submit',
      '#value' => t('End game now'),
      '#submit' => array('beergame_control_form_end'),
      '#attributes' => array('class' => array('button-secondary')),
    );
  }
  if ($game->status == 'finished') {
    $form['actions']['results'] = array(
      '#type' => 'link',
      '#title' => t('Show results'),
      '#href' => 'beergame/' . $game->id() . '/results',
      '#attributes' => array('class' => array('button')),
    );
  }
  if ($game->status != 'setup') {
    $form['actions']['reset'] = array(
      '#type' => 'link',
      '#title' => t('Reset game'),
      '#href' => 'beergame/' . $game->id() . '/reset',
      '#attributes' => array('class' => array('button', 'button-secondary')),
    );
  }
  return $form;
}

/**
 * Submit handler: starts the game.
 */
function beergame_control_form_start($form, &$form_state) {
  $game = $form_state['game'];
  if (!beergame_teams_load($game)) {
    backdrop_set_message(t('Add at least one team before starting the game.'), 'error');
    return;
  }
  if (!beergame_game_has_people($game) && empty($form_state['beergame_confirm_autoplay'])) {
    // Ask first; see beergame_control_form().
    $form_state['beergame_confirm_autoplay'] = TRUE;
    $form_state['rebuild'] = TRUE;
    return;
  }
  beergame_game_start($game);
  backdrop_set_message(t('The game has started. Players can now place their orders for week 1.'));
}

/**
 * Submit handler: pauses the game.
 */
function beergame_control_form_pause($form, &$form_state) {
  $game = $form_state['game'];
  $game->status = 'paused';
  // Remembered so the timer can carry on from the same point on resume.
  $game->settings['paused_at'] = REQUEST_TIME;
  $game->save();
  backdrop_set_message(t('The game is paused. Players cannot order until you resume.'));
}

/**
 * Submit handler: resumes the game.
 */
function beergame_control_form_resume($form, &$form_state) {
  $game = $form_state['game'];
  if (!empty($game->settings['paused_at'])) {
    // Give back the time the game spent paused.
    db_update('beergame_team')
      ->expression('deadline', 'deadline + :paused', array(':paused' => REQUEST_TIME - $game->settings['paused_at']))
      ->condition('gid', $game->id())
      ->condition('deadline', 0, '>')
      ->execute();
    unset($game->settings['paused_at']);
  }
  $game->status = 'running';
  $game->save();
  foreach (beergame_teams_load($game) as $team) {
    beergame_team_advance($game, $team->tid);
  }
  backdrop_set_message(t('The game has resumed.'));
}

/**
 * Submit handler: starts the week timer.
 */
function beergame_control_form_timer_start($form, &$form_state) {
  $game = $form_state['game'];
  beergame_timer_start($game);
  $seconds = $game->engine()->getSettings()['week_seconds'];
  backdrop_set_message(format_plural($seconds, 'The timer has started. Each team now has 1 second for every week.', 'The timer has started. Each team now has @count seconds for every week.'));
}

/**
 * Submit handler: stops the week timer.
 */
function beergame_control_form_timer_stop($form, &$form_state) {
  beergame_timer_stop($form_state['game']);
  backdrop_set_message(t('The timer has stopped. Teams can take as long as they like.'));
}

/**
 * Submit handler: ends the game early.
 */
function beergame_control_form_end($form, &$form_state) {
  $game = $form_state['game'];
  db_update('beergame_team')
    ->fields(array('status' => 'finished'))
    ->condition('gid', $game->id())
    ->execute();
  $game->status = 'finished';
  $game->save();
  backdrop_set_message(t('The game has ended. Players can now see the results.'));
}

/**
 * JSON callback: the facilitator's live view of all teams.
 *
 * @param BeerGame $game
 *   The game.
 */
function beergame_monitor_callback(BeerGame $game) {
  beergame_timer_check($game);
  $status_labels = beergame_status_labels();
  $table = beergame_monitor_table($game);
  return array(
    'status' => $game->status,
    'statusLabel' => $status_labels[$game->status],
    'html' => backdrop_render($table),
    'charts' => beergame_monitor_charts($game),
  );
}

/**
 * Collects each team's orders and inventory so far, for the live charts.
 *
 * @param BeerGame $game
 *   The game.
 *
 * @return array
 *   An array with:
 *   - teams: one entry per team, with its tid, name, the number of weeks
 *     played, and orders and effective inventory for each role.
 *   - demand: customer orders for every week any team has played.
 */
function beergame_monitor_charts(BeerGame $game) {
  $engine = $game->engine();
  $roles = array_keys(beergame_role_labels());
  $charts = array('teams' => array(), 'demand' => array());
  $last_week = 0;
  foreach (beergame_teams_load($game) as $team) {
    $history = beergame_team_history($team->tid);
    $chart = array('tid' => (int) $team->tid, 'name' => $team->name, 'weeks' => 0, 'orders' => array(), 'inventory' => array());
    foreach ($roles as $role) {
      $chart['orders'][$role] = array();
      $chart['inventory'][$role] = array();
      if (!empty($history[$role])) {
        foreach ($history[$role] as $week => $log) {
          $chart['orders'][$role][] = (int) $log->order_placed;
          $chart['inventory'][$role][] = (int) $log->inventory - (int) $log->backlog;
          $chart['weeks'] = max($chart['weeks'], (int) $week);
        }
      }
    }
    $last_week = max($last_week, $chart['weeks']);
    $charts['teams'][] = $chart;
  }
  for ($week = 1; $week <= $last_week; $week++) {
    $charts['demand'][] = $engine->demand($week);
  }
  return $charts;
}

/**
 * Page callback: hands a position over to the computer.
 *
 * @param BeerGame $game
 *   The game.
 * @param int $tid
 *   The team ID.
 * @param string $role
 *   The role.
 */
function beergame_computer_takeover_callback(BeerGame $game, $tid, $role) {
  if (!isset($_GET['token']) || !backdrop_valid_token($_GET['token'], 'beergame-computer-' . $tid . '-' . $role)) {
    return MENU_ACCESS_DENIED;
  }
  $labels = beergame_role_labels();
  if (!isset($labels[$role])) {
    return MENU_NOT_FOUND;
  }
  beergame_position_to_computer($game, $tid, $role);
  backdrop_set_message(t('Autoplay is now playing @role.', array('@role' => $labels[$role])));
  backdrop_goto('beergame/' . $game->id());
}

/**
 * Page callback: the player's board.
 *
 * @param BeerGame $game
 *   The game.
 */
function beergame_board_page(BeerGame $game) {
  global $user;
  beergame_timer_check($game, beergame_person_position($game, $user->uid, TRUE)->tid);
  $path = backdrop_get_path('module', 'beergame');
  $position = beergame_person_position($game, $user->uid, TRUE);
  $team = beergame_team_load($position->tid);
  $build['story'] = beergame_story($game, $position->role, $team->name);
  $build['chain'] = beergame_supply_chain($game, $position->role);
  $build['board'] = array(
    '#type' => 'container',
    '#attributes' => array('id' => 'beergame-board', 'class' => array('beergame-board')),
    'loading' => array('#markup' => '<p>' . t('Loading your position…') . '</p>'),
  );
  $build['#attached']['js'][] = $path . '/js/beergame.chart.js';
  $build['#attached']['js'][] = $path . '/js/beergame.board.js';
  $build['#attached']['js'][] = $path . '/js/beergame.story.js';
  $build['#attached']['library'][] = array('system', 'jquery.once');
  $build['#attached']['js'][] = array(
    'type' => 'setting',
    'data' => array(
      'beergame' => array(
        'stateUrl' => url('beergame/' . $game->id() . '/board-state'),
        'orderUrl' => url('beergame/' . $game->id() . '/order'),
        'token' => backdrop_get_token('beergame-order-' . $game->id()),
        'animations' => (bool) $game->engine()->getSettings()['animations'],
        // Facilitators who also play can start and stop the timer from here.
        'timerControl' => beergame_game_access('update', $game) && $game->engine()->getSettings()['week_seconds'] ? array(
          'url' => url('beergame/' . $game->id() . '/timer'),
          'token' => backdrop_get_token('beergame-timer-' . $game->id()),
          'icons' => array(
            'start' => icon('timer', array('attributes' => array('width' => 18, 'height' => 18, 'aria-hidden' => 'true'))),
            'stop' => icon('stop-circle', array('attributes' => array('width' => 18, 'height' => 18, 'aria-hidden' => 'true'))),
          ),
        ) : NULL,
        'orderChart' => (bool) $game->engine()->getSettings()['order_chart'],
        'motionIcons' => array(
          'on' => icon('pause-circle', array('attributes' => array('width' => 18, 'height' => 18, 'aria-hidden' => 'true'))),
          'off' => icon('play-circle', array('attributes' => array('width' => 18, 'height' => 18, 'aria-hidden' => 'true'))),
        ),
        'flyIcons' => array(
          'truck' => icon('truck-fill', array('attributes' => array('width' => 30, 'height' => 30, 'aria-hidden' => 'true'))),
          'envelope' => icon('envelope-simple-fill', array('attributes' => array('width' => 24, 'height' => 24, 'aria-hidden' => 'true'))),
        ),
        'statusIcons' => array(
          'ordered' => icon('check-circle-fill', array('attributes' => array('width' => 14, 'height' => 14, 'aria-hidden' => 'true'))),
          'deciding' => icon('hourglass', array('attributes' => array('width' => 14, 'height' => 14, 'aria-hidden' => 'true'))),
          'autoplay' => icon('robot', array('attributes' => array('width' => 14, 'height' => 14, 'aria-hidden' => 'true'))),
        ),
        'roleIcon' => icon('beer-stein-fill', array('attributes' => array('width' => 28, 'height' => 28, 'class' => array('beergame-role-icon'), 'aria-hidden' => 'true'))),
        'pollInterval' => (int) config_get('beergame.settings', 'poll_interval') * 1000,
        'initial' => beergame_board_state($game, $user->uid),
      ),
    ),
  );
  return $build;
}

/**
 * Builds the story that introduces a player to their role.
 *
 * The story uses the game's own settings, so the delays and costs it
 * describes are the ones the player will meet. It says nothing about customer
 * demand or when the game really ends, which would give the game away.
 *
 * @param BeerGame $game
 *   The game.
 * @param string $role
 *   The player's role.
 * @param string $team_name
 *   The player's team (brewery) name.
 *
 * @return array
 *   A render array.
 */
function beergame_story(BeerGame $game, $role, $team_name) {
  $settings = $game->engine()->getSettings();
  $role_labels = beergame_role_labels();
  $weeks = function ($count) {
    return format_plural($count, '1 week', '@count weeks');
  };
  $money = function ($amount) {
    return '$' . number_format($amount, 2);
  };
  $roles = BeerGameEngine::ROLES;
  $index = array_search($role, $roles);
  $downstream = $index > 0 ? backdrop_strtolower($role_labels[$roles[$index - 1]]) : '';
  $upstream = $role != 'factory' ? backdrop_strtolower($role_labels[$roles[$index + 1]]) : '';

  // The story: who the player is and what they decide.
  $story = array();
  $story[] = t('Welcome to @team. Your beer reaches thirsty customers through a chain of four businesses: the factory brews it, the distributor and wholesaler pass it along, and the retailer sells it. Beer moves down the chain; orders move up.', array('@team' => $team_name));
  switch ($role) {
    case 'retailer':
      $story[] = t('You run the shop. Customers buy from you every week, and you are the only one who sees how much they buy. You order from the wholesaler.');
      $story[] = t('Each week, beer arrives, customers come in, and you sell what you can.');
      break;

    case 'factory':
      $story[] = t('You run the factory. The distributor orders from you, and you decide how much to brew. You never see the customers, only the distributor\'s orders.');
      $story[] = t('Each week, fresh beer comes out of the brewhouse, a new order comes in, and you ship what you can.');
      break;

    default:
      $story[] = t('You run the @role. The @downstream orders from you, and you order from the @upstream. You never see the customers, only the @downstream\'s orders.', array(
        '@role' => $role == 'wholesaler' ? t('wholesale warehouse') : t('distribution centre'),
        '@downstream' => $downstream,
        '@upstream' => $upstream,
      ));
      $story[] = t('Each week, beer arrives, a new order comes in, and you ship what you can.');
  }
  $story[count($story) - 1] .= ' ' . t('Then you make your one decision:') . ' <strong>' . ($role == 'factory' ? t('how many cases to brew.') : t('how many cases to order.')) . '</strong>';
  $story[] = t('Your team wins by keeping the total cost of all four businesses as low as possible.');

  // The facts the player will need while playing.
  $facts = array();
  if ($role == 'factory') {
    $facts['clock'] = array(t('Delays'), t('Brewing takes @total: @request for your decision to reach the brewhouse, then @brewing to brew.', array(
      '@total' => $weeks($settings['production_request_delay'] + $settings['production_delay']),
      '@request' => $weeks($settings['production_request_delay']),
      '@brewing' => $weeks($settings['production_delay']),
    )));
  }
  else {
    $facts['clock'] = array(t('Delays'), t('Orders take @order to reach the @upstream. Beer takes @shipping more to reach you, or longer if they run out.', array(
      '@order' => $weeks($settings['order_delay']),
      '@shipping' => $weeks($settings['shipping_delay']),
      '@upstream' => $upstream,
    )));
  }
  $facts['coins'] = array(t('Inventory cost'), t('@holding a week for each case in your inventory.', array(
    '@holding' => $money($settings['holding_cost']),
  )));
  $facts['warning'] = array(t('Backlog penalty'), t('@backlog a week for each case you owe but cannot ship yet. Your backlog is shipped first, as soon as beer arrives.', array(
    '@backlog' => $money($settings['backlog_cost']),
  )));
  $start_values = array(
    '@inventory' => $settings['starting_inventory'],
    '@pipeline' => $settings['pipeline_initial'],
    '@demand' => $settings['demand_initial'],
    '@downstream' => $downstream,
  );
  switch ($role) {
    case 'retailer':
      $start = $settings['demand_initial'] == $settings['pipeline_initial']
        ? t('You start with @inventory cases in inventory. At first, @pipeline cases a week arrive, and customers buy the same.', $start_values)
        : t('You start with @inventory cases in inventory. At first, @pipeline cases a week arrive, and customers buy @demand a week.', $start_values);
      break;

    case 'factory':
      $start = t('You start with @inventory cases in inventory. At first, @pipeline cases a week finish brewing and are ordered from you, until the @downstream\'s own orders reach you.', $start_values);
      break;

    default:
      $start = t('You start with @inventory cases in inventory. At first, @pipeline cases a week arrive and are ordered from you, until the @downstream\'s own orders reach you.', $start_values);
  }
  $facts['package'] = array(t('Start'), $start);
  $facts['calendar'] = array(t('Length'), $weeks($settings['announced_weeks']) . '.');
  if ($settings['week_seconds']) {
    $facts['timer'] = array(t('Time limit'), format_plural($settings['week_seconds'], 'Your facilitator may allow 1 second a week. If time runs out, last week\'s order is repeated.', 'Your facilitator may allow @count seconds a week. If time runs out, last week\'s order is repeated.'));
  }

  $markup = '<div class="beergame-story-text">';
  foreach ($story as $paragraph) {
    $markup .= '<p>' . $paragraph . '</p>';
  }
  $markup .= '</div><div class="beergame-story-facts"><h3>' . t('Good to know') . '</h3><dl>';
  foreach ($facts as $icon => $fact) {
    $markup .= '<div class="beergame-story-fact">'
      . icon($icon, array('attributes' => array('width' => 20, 'height' => 20, 'aria-hidden' => 'true')))
      . '<dt>' . $fact[0] . '</dt><dd>' . $fact[1] . '</dd></div>';
  }
  $markup .= '</dl></div>';

  return array(
    '#type' => 'markup',
    '#markup' => '<details class="beergame-story" open data-beergame-story="' . $game->id() . '">'
      . '<summary class="beergame-story-summary">' . t('How to play: @role', array('@role' => $role_labels[$role])) . '</summary>'
      . '<div class="beergame-story-body">' . $markup
      . '<div class="beergame-story-actions"><button type="button" class="button beergame-story-close">' . t('Got it') . '</button></div>'
      . '</div></details>',
  );
}

/**
 * Builds the picture of the supply chain, with the player's position marked.
 *
 * Orders travel from the customers up to the factory, and beer travels back
 * down. Each link is labelled with how long orders and beer take to cross it.
 *
 * @param BeerGame $game
 *   The game.
 * @param string $role
 *   The player's role.
 *
 * @return array
 *   A render array.
 */
function beergame_supply_chain(BeerGame $game, $role) {
  $settings = $game->engine()->getSettings();
  $role_labels = beergame_role_labels();
  $icon = function ($name, $size = 28) {
    return icon($name, array('attributes' => array('width' => $size, 'height' => $size, 'aria-hidden' => 'true')));
  };
  $weeks = function ($count) {
    return format_plural($count, '1 wk', '@count wk');
  };
  $nodes = array(
    'customers' => array('label' => t('Customers'), 'icon' => 'users-three'),
    'retailer' => array('label' => $role_labels['retailer'], 'icon' => 'storefront'),
    'wholesaler' => array('label' => $role_labels['wholesaler'], 'icon' => 'warehouse'),
    'distributor' => array('label' => $role_labels['distributor'], 'icon' => 'truck'),
    'factory' => array('label' => $role_labels['factory'], 'icon' => 'factory'),
  );

  $items = array();
  $previous = NULL;
  foreach ($nodes as $key => $node) {
    if ($previous) {
      // Customers buy straight from the shop, so that link has no delays.
      $delayed = $previous != 'customers';
      $items[] = '<li class="beergame-chain-link" aria-hidden="true" data-downstream="' . $previous . '" data-upstream="' . $key . '">'
        . '<span class="beergame-chain-orders">' . t('orders') . ' ' . $icon('arrow-right', 16) . ($delayed ? ' <small>' . $weeks($settings['order_delay']) . '</small>' : '') . '</span>'
        . '<span class="beergame-chain-beer">' . $icon('arrow-left', 16) . ' ' . t('beer') . ($delayed ? ' <small>' . $weeks($settings['shipping_delay']) . '</small>' : '') . '</span>'
        . '</li>';
    }
    $classes = array('beergame-chain-node', 'beergame-chain-' . $key);
    $you = '';
    if ($key == $role) {
      $classes[] = 'is-you';
      $you = '<span class="beergame-chain-you">' . t('You') . '</span>';
    }
    $note = '';
    if ($key == 'factory') {
      $note = '<small class="beergame-chain-note">' . t('brews in @time', array('@time' => $weeks($settings['production_request_delay'] + $settings['production_delay']))) . '</small>';
    }
    // Filled in by beergame.board.js with whether this week's order is in.
    $status = $key == 'customers' ? '' : '<span class="beergame-chain-status" data-role="' . $key . '"></span>';
    $items[] = '<li class="' . implode(' ', $classes) . '">' . $you . $icon($nodes[$key]['icon']) . '<span class="beergame-chain-label">' . $node['label'] . '</span>' . $note . $status . '</li>';
    $previous = $key;
  }

  return array(
    '#type' => 'markup',
    '#markup' => '<figure class="beergame-chain">'
      . '<ol class="beergame-chain-list">' . implode('', $items) . '</ol>'
      . '<figcaption class="beergame-chain-caption"><span>' . t('Orders travel up the chain, from customers to the factory. Beer travels back down. You are the @role.', array('@role' => backdrop_strtolower($role_labels[$role]))) . '</span></figcaption>'
      . '</figure>',
  );
}

/**
 * Builds the data a player's board shows.
 *
 * Only information the player would see at a physical board is included:
 * their own stock, backlog, incoming order, and the beer on its way to them.
 *
 * @param BeerGame $game
 *   The game.
 * @param int $uid
 *   The player's user ID.
 *
 * @return array
 *   Board data for beergame.board.js.
 */
function beergame_board_state(BeerGame $game, $uid) {
  $position = beergame_person_position($game, $uid, TRUE);
  $team = beergame_team_load($position->tid);
  $role = $position->role;
  $settings = $game->engine()->getSettings();
  $role_labels = beergame_role_labels();
  $status_labels = beergame_status_labels();

  $people = 0;
  $ordered = 0;
  // Whether each position has ordered this week, without saying how much.
  $team_status = array();
  foreach ($team->positions as $team_role => $team_position) {
    if ($team_position->uid) {
      $people++;
      if (isset($team_position->pending_order)) {
        $ordered++;
      }
      $team_status[$team_role] = isset($team_position->pending_order) ? 'ordered' : 'deciding';
    }
    else {
      $team_status[$team_role] = 'autoplay';
    }
  }

  $data = array(
    'gameStatus' => $game->status,
    'gameStatusLabel' => $status_labels[$game->status],
    'teamName' => $team->name,
    'teamStatus' => $team->status,
    'week' => (int) $team->week,
    'announcedWeeks' => (int) $settings['announced_weeks'],
    'role' => $role,
    'roleLabel' => $role_labels[$role],
    'upstreamLabel' => $role == 'factory' ? t('the brewery') : $role_labels[BeerGameEngine::ROLES[array_search($role, BeerGameEngine::ROLES) + 1]],
    'downstreamLabel' => $role == 'retailer' ? t('customers') : $role_labels[BeerGameEngine::ROLES[array_search($role, BeerGameEngine::ROLES) - 1]],
    'holdingCost' => (float) $settings['holding_cost'],
    'backlogCost' => (float) $settings['backlog_cost'],
    'people' => $people,
    'ordered' => $ordered,
    'positionStatus' => $team_status,
    'pendingOrder' => isset($team->positions[$role]->pending_order) ? (int) $team->positions[$role]->pending_order : NULL,
    'secondsLeft' => $position->former ? NULL : beergame_timer_seconds_left($game, $team),
    'timerRunning' => !empty($game->settings['timer_running']),
    // The person's position was handed to the computer or someone else.
    'handedOver' => $position->former,
    'resultsUrl' => beergame_game_access('results', $game) ? url('beergame/' . $game->id() . '/results') : NULL,
    'position' => NULL,
    'history' => array(),
  );

  if (!empty($team->state['positions'][$role])) {
    $values = $team->state['positions'][$role];
    $data['position'] = array(
      'inventory' => $values['inventory'],
      'backlog' => $values['backlog'],
      'incomingOrder' => $values['incoming_order'],
      'delivered' => $values['delivered'],
      'shipped' => $values['shipped'],
      'costWeek' => $values['cost_week'],
      'costTotal' => $values['cost_total'],
      'inTransit' => array_values($values['ship_in']),
    );
  }

  $history = beergame_team_history($team->tid, $role);
  if (!empty($history[$role])) {
    foreach ($history[$role] as $row) {
      $data['history'][] = array(
        'week' => (int) $row->week,
        'incomingOrder' => (int) $row->incoming_order,
        'delivered' => (int) $row->delivered,
        'shipped' => (int) $row->shipped,
        'inventory' => (int) $row->inventory,
        'backlog' => (int) $row->backlog,
        'order' => (int) $row->order_placed,
        'cost' => (float) $row->cost,
        'timedOut' => (bool) $row->timed_out,
        'computer' => (bool) $row->computer,
      );
    }
  }
  return $data;
}

/**
 * JSON callback: the player's current board.
 *
 * @param BeerGame $game
 *   The game.
 */
function beergame_board_state_callback(BeerGame $game) {
  backdrop_page_is_cacheable(FALSE);
  $position = beergame_person_position($game, $GLOBALS['user']->uid, TRUE);
  beergame_timer_check($game, $position->tid);
  return beergame_board_state($game, $GLOBALS['user']->uid);
}

/**
 * JSON callback: places the player's order for the week.
 *
 * Expects a POST with order, week and token.
 *
 * @param BeerGame $game
 *   The game.
 */
function beergame_order_callback(BeerGame $game) {
  global $user;
  backdrop_page_is_cacheable(FALSE);
  if ($_SERVER['REQUEST_METHOD'] != 'POST' || !isset($_POST['token']) || !backdrop_valid_token($_POST['token'], 'beergame-order-' . $game->id())) {
    return MENU_ACCESS_DENIED;
  }
  $order = isset($_POST['order']) ? $_POST['order'] : '';
  if (!is_numeric($order) || (int) $order != $order || $order < 0) {
    $result = t('Please enter a whole number of cases, zero or more.');
  }
  else {
    $week = isset($_POST['week']) ? (int) $_POST['week'] : 0;
    $result = beergame_place_order($game, $user->uid, (int) $order, $week);
  }
  return array(
    'ok' => $result === TRUE,
    'message' => $result === TRUE ? '' : $result,
    'state' => beergame_board_state(beergame_game_load($game->id()), $user->uid),
  );
}

/**
 * Page callback: starts or stops the week timer from a facilitator's board.
 *
 * @param BeerGame $game
 *   The game.
 *
 * @return array|int
 *   The updated board data, or MENU_ACCESS_DENIED.
 */
function beergame_timer_callback(BeerGame $game) {
  global $user;
  backdrop_page_is_cacheable(FALSE);
  if ($_SERVER['REQUEST_METHOD'] != 'POST' || !isset($_POST['token']) || !backdrop_valid_token($_POST['token'], 'beergame-timer-' . $game->id())) {
    return MENU_ACCESS_DENIED;
  }
  $action = isset($_POST['timer']) ? $_POST['timer'] : '';
  if ($action == 'start' && $game->status == 'running' && $game->engine()->getSettings()['week_seconds'] && empty($game->settings['timer_running'])) {
    beergame_timer_start($game);
  }
  elseif ($action == 'stop' && !empty($game->settings['timer_running'])) {
    beergame_timer_stop($game);
  }
  return array(
    'state' => beergame_board_state(beergame_game_load($game->id()), $user->uid),
  );
}

/**
 * Page callback: the debrief, with costs and graphs for every team.
 *
 * @param BeerGame $game
 *   The game.
 */
function beergame_results_page(BeerGame $game) {
  $engine = $game->engine();
  $role_labels = beergame_role_labels();
  $teams = beergame_teams_load($game);

  $last_week = 0;
  $chart_teams = array();
  $cost_rows = array();
  foreach ($teams as $team) {
    $history = beergame_team_history($team->tid);
    $chart_team = array('name' => $team->name, 'roles' => array());
    $row = array('team' => check_plain($team->name));
    $total = 0;
    $team_weeks = 0;
    foreach ($role_labels as $role => $label) {
      $orders = array();
      $inventory = array();
      $cost = 0;
      if (!empty($history[$role])) {
        foreach ($history[$role] as $week => $log) {
          $orders[] = (int) $log->order_placed;
          $inventory[] = (int) $log->inventory - (int) $log->backlog;
          $cost += $log->cost;
          $last_week = max($last_week, $week);
          $team_weeks = max($team_weeks, $week);
        }
      }
      $chart_team['roles'][$role] = array('orders' => $orders, 'inventory' => $inventory);
      $row[$role] = '$' . number_format($cost, 2);
      $total += $cost;
    }
    $row['total'] = '<strong>$' . number_format($total, 2) . '</strong>';
    // Compare over the weeks this team played, in case the game ended early.
    $row['benchmark'] = $team_weeks ? beergame_benchmark_difference($total, array_sum(beergame_benchmark($game, $team_weeks))) : '-';
    $cost_rows[] = array('total' => $total, 'row' => $row);
    $chart_teams[] = $chart_team;
  }

  if (!$last_week) {
    return array('#markup' => '<p>' . t('No weeks have been played yet.') . '</p>');
  }

  usort($cost_rows, function ($a, $b) {
    return $a['total'] < $b['total'] ? -1 : ($a['total'] > $b['total'] ? 1 : 0);
  });
  $rows = array();
  foreach ($cost_rows as $rank => $cost_row) {
    $rows[] = array_merge(array($rank + 1), array_values($cost_row['row']));
  }
  $benchmark = beergame_benchmark($game, $last_week);
  $benchmark_row = array('-', t('Computers alone'));
  foreach (array_keys($role_labels) as $role) {
    $benchmark_row[] = '$' . number_format($benchmark[$role], 2);
  }
  $benchmark_row[] = '$' . number_format(array_sum($benchmark), 2);
  $benchmark_row[] = '';
  $rows[] = array('data' => $benchmark_row, 'class' => array('beergame-benchmark-row'));
  $header = array(t('Rank'), t('Team'));
  foreach ($role_labels as $label) {
    $header[] = $label;
  }
  $header[] = t('Total cost');
  $header[] = t('vs computers');

  $demand = array();
  for ($week = 1; $week <= $last_week; $week++) {
    $demand[] = $engine->demand($week);
  }

  $build['intro'] = array(
    '#markup' => '<p>' . t('Costs are $@holding per case of inventory and $@backlog per case of backlog, every week. The team with the lowest total cost wins, but the real lesson is in the graphs: look for the pattern every team shares.', array(
      '@holding' => number_format($game->settings['holding_cost'], 2),
      '@backlog' => number_format($game->settings['backlog_cost'], 2),
    )) . '</p>',
  );
  $build['costs'] = array(
    '#theme' => 'table',
    '#caption' => t('Total costs'),
    '#header' => $header,
    '#rows' => $rows,
    '#suffix' => '<p class="description">' . t('"Computers alone" is a team of four computer players facing the same customer demand. The computers order like a typical first-time player.') . '</p>',
  );
  $build['charts'] = array(
    '#type' => 'container',
    '#attributes' => array('id' => 'beergame-charts', 'class' => array('beergame-charts')),
  );
  $build['demand'] = array(
    '#type' => 'details',
    '#summary' => t('Reveal what customers actually ordered'),
    '#details' => '<p>' . t('Before opening this, ask everyone except the retailers to sketch what they think customer demand looked like.') . '</p><p><strong>' . beergame_demand_summary($game) . '</strong></p><div id="beergame-demand-chart" class="beergame-chart"></div>',
  );
  $build['#attached']['js'][] = backdrop_get_path('module', 'beergame') . '/js/beergame.chart.js';
  $build['#attached']['js'][] = backdrop_get_path('module', 'beergame') . '/js/beergame.results.js';
  $build['#attached']['library'][] = array('system', 'jquery.once');
  $build['#attached']['js'][] = array(
    'type' => 'setting',
    'data' => array(
      'beergame' => array(
        'results' => array(
          'teams' => $chart_teams,
          'demand' => $demand,
          'roleLabels' => $role_labels,
          'labels' => array(
            'orders' => t('Orders placed'),
            'inventory' => t('Effective inventory (backlog shown below zero)'),
            'demand' => t('Customer orders'),
            'week' => t('Week'),
            'cases' => t('Cases'),
          ),
        ),
      ),
    ),
  );
  return $build;
}

/**
 * JSON callback: autocompletes account names for team assignment.
 *
 * @param string $string
 *   The partial name typed so far.
 */
function beergame_people_autocomplete($string = '') {
  $matches = array();
  if ($string !== '') {
    $result = db_select('users', 'u')
      ->fields('u', array('name'))
      ->condition('name', db_like($string) . '%', 'LIKE')
      ->condition('status', 1)
      ->range(0, 10)
      ->execute();
    foreach ($result as $account) {
      $matches[$account->name] = check_plain($account->name);
    }
  }
  return $matches;
}
