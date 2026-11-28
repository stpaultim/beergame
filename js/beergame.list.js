/**
 * @file
 * Keeps "Delete selected games" off until a game is ticked.
 */
(function ($) {

  'use strict';

  Backdrop.behaviors.beergameDeleteSelected = {
    attach: function (context) {
      $('.beergame-delete-selected', context).once('beergame-delete-selected').each(function () {
        var $button = $(this);
        var $form = $button.closest('form');
        var update = function () {
          var ticked = $form.find('table input[type="checkbox"]:checked').length > 0;
          $button.prop('disabled', !ticked);
        };
        $form.on('change', 'table input[type="checkbox"]', update);
        update();
      });
    }
  };

})(jQuery);
